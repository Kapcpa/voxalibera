#include "engine/plugins/builtin/reverb.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double SMOOTHING_SECONDS = 0.05;
	constexpr double ROOM_SMOOTHING_SECONDS = 0.3;
	constexpr float PERCENT = 100.0f;
	constexpr float MILLISECONDS = 1000.0f;
	constexpr float LONGEST_PRE_DELAY = 200.0f;
	constexpr float SMALLEST_SCALE = 0.3f;
	constexpr float LARGEST_SCALE = 1.7f;
	constexpr float DECAY_EXPONENT = -3.0f;
	constexpr float SILENCE_DECAYS = 100.0f / 60.0f;
	constexpr float DRIFT_MILLISECONDS = 0.25f;
	constexpr float LINE_INPUT_LEVEL = 0.5f;
	constexpr float MATRIX_SCALE = 0.35355339f;

	constexpr std::array<float, 8> LINE_MILLISECONDS{23.1f, 27.7f, 31.9f, 36.7f, 41.3f, 47.9f, 53.3f, 61.1f};
	constexpr std::array<float, 8> DRIFT_HERTZ{0.31f, 0.43f, 0.57f, 0.71f, 0.37f, 0.53f, 0.67f, 0.83f};
	constexpr std::array<float, 8> LINE_SIGNS{1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f};
	constexpr std::array<std::array<float, 4>, 2> DIFFUSER_MILLISECONDS{{{3.6f, 4.8f, 9.3f, 12.7f}, {3.9f, 5.3f, 8.7f, 13.3f}}};
	constexpr std::array<float, 4> DIFFUSER_AMOUNTS{0.75f, 0.75f, 0.625f, 0.625f};

	void mix_lines(std::array<float, 8>& values)
	{
		for (size_t stride = 1; stride < values.size(); stride *= 2)
			for (size_t index = 0; index < values.size(); ++index)
				if ((index & stride) == 0) {
					const auto first = values[index];
					const auto second = values[index + stride];
					values[index] = first + second;
					values[index + stride] = first - second;
				}

		for (auto& value : values)
			value *= MATRIX_SCALE;
	}
}

Reverb::Reverb() : size(add_parameter({.key = "size", .name = "Size", .maximum = PERCENT, .default_value = 50.0f, .unit = "%", .decimals = 0})), decay(add_parameter({.key = "decay", .name = "Decay", .minimum = 0.2f, .maximum = 12.0f, .default_value = 2.0f, .unit = "s", .centre = 2.0f})), pre_delay(add_parameter({.key = "pre-delay", .name = "Pre-delay", .maximum = LONGEST_PRE_DELAY, .default_value = 15.0f, .unit = "ms", .decimals = 0, .centre = 40.0f})), damping(add_parameter({.key = "damping", .name = "Damping", .minimum = 1000.0f, .maximum = 20000.0f, .default_value = 6000.0f, .unit = "Hz", .decimals = 0, .centre = 5000.0f})), low_cut(add_parameter({.key = "low-cut", .name = "Low Cut", .minimum = 20.0f, .maximum = 1000.0f, .default_value = 120.0f, .unit = "Hz", .decimals = 0, .centre = 150.0f})), mix(add_parameter({.key = "mix", .name = "Mix", .maximum = PERCENT, .default_value = PERCENT, .unit = "%", .decimals = 0}))
{
}

int Reverb::tail_samples() const
{
	return (int) std::ceil((decay.value() * SILENCE_DECAYS + pre_delay.value() / MILLISECONDS) * sample_rate);
}

float Reverb::Diffuser::process(float input)
{
	const auto delayed = delay.read_whole(length - 1);
	const auto fed = input - amount * delayed;
	delay.push(fed);
	return delayed + amount * fed;
}

float Reverb::Line::drift()
{
	phase += phase_step;

	if (phase >= 1.0f)
		phase -= 2.0f;

	return 4.0f * phase * (1.0f - std::abs(phase));
}

void Reverb::prepare(const PluginProcessContext& context)
{
	sample_rate = context.sample_rate;
	const auto samples_per_millisecond = (float) sample_rate / MILLISECONDS;
	drift_samples = DRIFT_MILLISECONDS * samples_per_millisecond;

	for (size_t channel = 0; channel < CHANNELS; ++channel) {
		auto& input = inputs[channel];
		input.pre_delay.set_longest(LONGEST_PRE_DELAY * samples_per_millisecond + FractionalDelay::SHORTEST);
		input.low_cut.reset();

		for (size_t index = 0; index < DIFFUSERS; ++index) {
			auto& diffuser = input.diffusers[index];
			diffuser.length = (size_t) std::lround(DIFFUSER_MILLISECONDS[channel][index] * samples_per_millisecond);
			diffuser.amount = DIFFUSER_AMOUNTS[index];
			diffuser.delay.set_longest((float) diffuser.length);
		}
	}

	for (size_t index = 0; index < LINES; ++index) {
		auto& line = lines[index];
		line.length = LINE_MILLISECONDS[index] * samples_per_millisecond;
		line.delay.set_longest(line.length * LARGEST_SCALE + drift_samples);
		line.damping.reset();
		line.phase = 0.0f;
		line.phase_step = 2.0f * DRIFT_HERTZ[index] / (float) sample_rate;
	}

	size_scale.reset(sample_rate, ROOM_SMOOTHING_SECONDS);
	pre_delay_samples.reset(sample_rate, ROOM_SMOOTHING_SECONDS);
	decay_seconds.reset(sample_rate, SMOOTHING_SECONDS);
	damping_hertz.reset(sample_rate, SMOOTHING_SECONDS);
	low_cut_hertz.reset(sample_rate, SMOOTHING_SECONDS);
	dry_gain.reset(sample_rate, SMOOTHING_SECONDS);
	wet_gain.reset(sample_rate, SMOOTHING_SECONDS);
	set_targets();

	const auto jump = [](auto& smoothed) { smoothed.setCurrentAndTargetValue(smoothed.getTargetValue()); };
	jump(size_scale);
	jump(pre_delay_samples);
	jump(decay_seconds);
	jump(damping_hertz);
	jump(low_cut_hertz);
	jump(dry_gain);
	jump(wet_gain);
	update_room();
	update_filters();
}

void Reverb::set_targets()
{
	const auto amount = mix.value() / PERCENT;
	size_scale.setTargetValue(juce::jmap(size.value() / PERCENT, SMALLEST_SCALE, LARGEST_SCALE));
	pre_delay_samples.setTargetValue(pre_delay.value() * (float) sample_rate / MILLISECONDS);
	decay_seconds.setTargetValue(decay.value());
	damping_hertz.setTargetValue(damping.value());
	low_cut_hertz.setTargetValue(low_cut.value());
	dry_gain.setTargetValue(std::min(1.0f, 2.0f * (1.0f - amount)));
	wet_gain.setTargetValue(std::min(1.0f, 2.0f * amount));
}

void Reverb::update_room()
{
	const auto decay_samples = decay_seconds.getCurrentValue() * (float) sample_rate;
	auto kept_energy = 0.0f;

	for (auto& line : lines) {
		line.feedback = std::pow(10.0f, DECAY_EXPONENT * line.length * size_scale.getCurrentValue() / decay_samples);
		kept_energy += line.feedback * line.feedback / (float) LINES;
	}

	loudness = std::sqrt(1.0f - kept_energy);
}

void Reverb::update_filters()
{
	const auto low = SvfCoefficients::make(FilterShape::highpass, sample_rate, low_cut_hertz.getCurrentValue(), butterworth_q(2, 0));

	for (auto& input : inputs)
		input.low_cut.set(low);

	for (auto& line : lines)
		line.damping.set_cutoff(damping_hertz.getCurrentValue(), sample_rate);
}

Reverb::Frame Reverb::diffuse(const Frame& dry)
{
	const auto delay = FractionalDelay::SHORTEST + pre_delay_samples.getNextValue();
	Frame diffused;

	for (size_t channel = 0; channel < CHANNELS; ++channel) {
		auto& input = inputs[channel];
		input.pre_delay.push(dry[channel]);
		diffused[channel] = input.low_cut.process(input.pre_delay.read(delay));

		for (auto& diffuser : input.diffusers)
			diffused[channel] = diffuser.process(diffused[channel]);
	}

	return diffused;
}

Reverb::Frame Reverb::ring(const Frame& input)
{
	const auto scale = size_scale.getCurrentValue();
	std::array<float, LINES> values;
	auto output = input;

	for (size_t index = 0; index < LINES; ++index) {
		auto& line = lines[index];
		const auto delayed = line.delay.read(line.length * scale + drift_samples * line.drift() - 1.0f);
		values[index] = line.feedback * line.damping.lowpass(delayed);
		output[index % CHANNELS] += LINE_SIGNS[index] * values[index];
	}

	mix_lines(values);

	for (size_t index = 0; index < LINES; ++index)
		lines[index].delay.push(values[index] + LINE_INPUT_LEVEL * input[index % CHANNELS]);

	return output;
}

void Reverb::process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead&)
{
	set_targets();
	auto* left = buffer.getWritePointer(0);
	auto* right = buffer.getWritePointer(1);

	for (int index = 0; index < sample_count; ++index) {
		if (size_scale.isSmoothing() || decay_seconds.isSmoothing()) {
			size_scale.getNextValue();
			decay_seconds.getNextValue();
			update_room();
		}

		if (damping_hertz.isSmoothing() || low_cut_hertz.isSmoothing()) {
			damping_hertz.getNextValue();
			low_cut_hertz.getNextValue();
			update_filters();
		}

		const auto wet = ring(diffuse({left[index], right[index]}));
		const auto dry_level = dry_gain.getNextValue();
		const auto wet_level = wet_gain.getNextValue() * loudness;
		left[index] = dry_level * left[index] + wet_level * wet[0];
		right[index] = dry_level * right[index] + wet_level * wet[1];
	}
}
