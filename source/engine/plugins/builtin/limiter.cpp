#include "engine/plugins/builtin/limiter.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double SMOOTHING_SECONDS = 0.02;
	constexpr double LOOKAHEAD_SECONDS = 0.004;
	constexpr float RELEASES_TO_REST = 6.0f;
	constexpr float MILLISECONDS = 1000.0f;
}

Limiter::Limiter() : input(add_parameter({.key = "input", .name = "Input", .maximum = 24.0f, .unit = "dB"})), ceiling(add_parameter({.key = "ceiling", .name = "Ceiling", .minimum = -12.0f, .maximum = 0.0f, .default_value = -1.0f, .unit = "dB"})), release(add_parameter({.key = "release", .name = "Release", .minimum = 10.0f, .maximum = 1000.0f, .default_value = 100.0f, .unit = "ms", .decimals = 0, .centre = 100.0f}))
{
}

int Limiter::tail_samples() const
{
	return (int) std::ceil(RELEASES_TO_REST * release.value() / MILLISECONDS * sample_rate);
}

void Limiter::prepare(const PluginProcessContext& context)
{
	sample_rate = context.sample_rate;
	lookahead = (int) std::lround(LOOKAHEAD_SECONDS * sample_rate);
	const auto window = (size_t) lookahead + 1;

	for (auto& delay : delays)
		delay.set_longest((float) lookahead);

	lowest_ahead.prepare(window);
	smoothing.prepare(window, 1.0f);
	released_gain = 1.0f;

	input_gain.reset(sample_rate, SMOOTHING_SECONDS);
	ceiling_gain.reset(sample_rate, SMOOTHING_SECONDS);
	set_targets();
	input_gain.setCurrentAndTargetValue(input_gain.getTargetValue());
	ceiling_gain.setCurrentAndTargetValue(ceiling_gain.getTargetValue());
}

void Limiter::set_targets()
{
	input_gain.setTargetValue(juce::Decibels::decibelsToGain(input.value()));
	ceiling_gain.setTargetValue(juce::Decibels::decibelsToGain(ceiling.value()));
}

float Limiter::gain_for(float peak, float highest, float releasing)
{
	const auto needed = lowest_ahead.process(peak > highest ? highest / peak : 1.0f);
	released_gain = std::min(needed, released_gain + releasing * (needed - released_gain));
	return smoothing.process(released_gain);
}

void Limiter::process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead&)
{
	set_targets();
	const auto releasing = 1.0f - (float) std::exp(-MILLISECONDS / (release.value() * sample_rate));
	auto* const* channels = buffer.getArrayOfWritePointers();
	auto lowest_gain = 1.0f;

	for (int index = 0; index < sample_count; ++index) {
		const auto drive = input_gain.getNextValue();
		const auto highest = ceiling_gain.getNextValue();
		auto peak = 0.0f;

		for (size_t channel = 0; channel < CHANNELS; ++channel) {
			const auto driven = drive * channels[channel][index];
			delays[channel].push(driven);
			peak = std::max(peak, std::abs(driven));
		}

		const auto gain = gain_for(peak, highest, releasing);
		lowest_gain = std::min(lowest_gain, gain);

		for (size_t channel = 0; channel < CHANNELS; ++channel)
			channels[channel][index] = std::clamp(gain * delays[channel].read_whole((size_t) lookahead), -highest, highest);
	}

	meter.measure(-juce::Decibels::gainToDecibels(lowest_gain));
}
