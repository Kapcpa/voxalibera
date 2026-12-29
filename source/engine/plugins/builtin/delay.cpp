#include "engine/plugins/builtin/delay.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double SMOOTHING_SECONDS = 0.05;
	constexpr double TIME_SMOOTHING_SECONDS = 0.2;
	constexpr float PERCENT = 100.0f;
	constexpr float MILLISECONDS = 1000.0f;
	constexpr float SECONDS_PER_MINUTE = 60.0f;
	constexpr float LONGEST_SECONDS = 6.0f;
	constexpr float TAIL_DB = 60.0f;
	constexpr size_t LEFT = 0;
	constexpr size_t RIGHT = 1;
	const juce::StringArray NOTE_CHOICES{"Free", "1/16", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2"};
	constexpr std::array<float, 9> NOTE_QUARTERS{0.0f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 2.0f / 3.0f, 1.0f, 1.5f, 2.0f};
	constexpr float DEFAULT_NOTE = 6.0f;
	const juce::StringArray PING_PONG_CHOICES{"Off", "On"};

	float blend(float from, float to, float amount)
	{
		return from + amount * (to - from);
	}
}

Delay::Delay() : note(add_parameter({.key = "note", .name = "Note", .default_value = DEFAULT_NOTE, .choices = NOTE_CHOICES})), time(add_parameter({.key = "time", .name = "Free Time", .minimum = 1.0f, .maximum = 2000.0f, .default_value = 350.0f, .unit = "ms", .decimals = 0, .centre = 350.0f})), feedback(add_parameter({.key = "feedback", .name = "Feedback", .maximum = 95.0f, .default_value = 35.0f, .unit = "%", .decimals = 0})), ping_pong(add_parameter({.key = "ping-pong", .name = "Ping-pong", .choices = PING_PONG_CHOICES})), low_cut(add_parameter({.key = "low-cut", .name = "Low Cut", .minimum = 20.0f, .maximum = 1000.0f, .default_value = 100.0f, .unit = "Hz", .decimals = 0, .centre = 150.0f})), high_cut(add_parameter({.key = "high-cut", .name = "High Cut", .minimum = 1000.0f, .maximum = 20000.0f, .default_value = 6000.0f, .unit = "Hz", .decimals = 0, .centre = 5000.0f})), mix(add_parameter({.key = "mix", .name = "Mix", .maximum = PERCENT, .default_value = PERCENT, .unit = "%", .decimals = 0})), current_seconds(LONGEST_SECONDS)
{
}

float Delay::wanted_seconds(const Tempo& tempo) const
{
	const auto quarters = NOTE_QUARTERS[(size_t) juce::roundToInt(note.value())];

	if (quarters <= 0.0f)
		return time.value() / MILLISECONDS;

	return std::min(LONGEST_SECONDS, quarters * SECONDS_PER_MINUTE / (float) tempo.quarter_notes_per_minute);
}

int Delay::tail_samples() const
{
	const auto gain = feedback.value() / PERCENT;
	const auto repeats = gain > 0.0f ? std::ceil(TAIL_DB / -juce::Decibels::gainToDecibels(gain)) : 0.0f;
	return (int) std::ceil((repeats + 1.0f) * current_seconds.load(std::memory_order_relaxed) * sample_rate);
}

void Delay::prepare(const PluginProcessContext& context)
{
	sample_rate = context.sample_rate;
	started = false;
	current_seconds.store(LONGEST_SECONDS, std::memory_order_relaxed);

	for (auto& echo : echoes) {
		echo.line.set_longest(LONGEST_SECONDS * (float) sample_rate);
		echo.low_cut.reset();
		echo.high_cut.reset();
	}

	delay_samples.reset(sample_rate, TIME_SMOOTHING_SECONDS);

	for (auto* smoothed : {&feedback_gain, &crossing, &dry_gain, &wet_gain})
		smoothed->reset(sample_rate, SMOOTHING_SECONDS);

	low_cut_hertz.reset(sample_rate, SMOOTHING_SECONDS);
	high_cut_hertz.reset(sample_rate, SMOOTHING_SECONDS);
	set_targets();

	for (auto* smoothed : {&feedback_gain, &crossing, &dry_gain, &wet_gain})
		smoothed->setCurrentAndTargetValue(smoothed->getTargetValue());

	low_cut_hertz.setCurrentAndTargetValue(low_cut.value());
	high_cut_hertz.setCurrentAndTargetValue(high_cut.value());
	update_filters();
}

void Delay::set_targets()
{
	const auto amount = mix.value() / PERCENT;
	feedback_gain.setTargetValue(feedback.value() / PERCENT);
	crossing.setTargetValue(ping_pong.value());
	low_cut_hertz.setTargetValue(low_cut.value());
	high_cut_hertz.setTargetValue(high_cut.value());
	dry_gain.setTargetValue(std::min(1.0f, 2.0f * (1.0f - amount)));
	wet_gain.setTargetValue(std::min(1.0f, 2.0f * amount));
}

void Delay::update_filters()
{
	for (auto& echo : echoes) {
		echo.low_cut.set_cutoff(low_cut_hertz.getCurrentValue(), sample_rate);
		echo.high_cut.set_cutoff(high_cut_hertz.getCurrentValue(), sample_rate);
	}
}

void Delay::process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead)
{
	const auto seconds = wanted_seconds(playhead.tempo);
	current_seconds.store(seconds, std::memory_order_relaxed);
	delay_samples.setTargetValue(seconds * (float) sample_rate);

	if (!started)
		delay_samples.setCurrentAndTargetValue(delay_samples.getTargetValue());

	started = true;
	set_targets();
	auto* left = buffer.getWritePointer(0);
	auto* right = buffer.getWritePointer(1);

	for (int index = 0; index < sample_count; ++index) {
		if (low_cut_hertz.isSmoothing() || high_cut_hertz.isSmoothing()) {
			low_cut_hertz.getNextValue();
			high_cut_hertz.getNextValue();
			update_filters();
		}

		const auto delay = delay_samples.getNextValue();
		std::array<float, CHANNELS> wet;

		for (size_t channel = 0; channel < CHANNELS; ++channel) {
			auto& echo = echoes[channel];
			wet[channel] = echo.high_cut.lowpass(echo.low_cut.highpass(echo.line.read(delay - 1.0f)));
		}

		const auto cross = crossing.getNextValue();
		const auto kept = feedback_gain.getNextValue();
		const auto both = 0.5f * (left[index] + right[index]);
		echoes[LEFT].line.push(blend(left[index], both, cross) + kept * blend(wet[LEFT], wet[RIGHT], cross));
		echoes[RIGHT].line.push(blend(right[index], 0.0f, cross) + kept * blend(wet[RIGHT], wet[LEFT], cross));

		const auto dry_level = dry_gain.getNextValue();
		const auto wet_level = wet_gain.getNextValue();
		left[index] = dry_level * left[index] + wet_level * wet[LEFT];
		right[index] = dry_level * right[index] + wet_level * wet[RIGHT];
	}
}
