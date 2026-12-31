#include "engine/playback/levels.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
	const float FADER_SKEW = std::log(0.5f) / std::log((FADER_CENTRE_DB - SILENT_DB) / (LOUDEST_FADER_DB - SILENT_DB));

	void raise_to(std::atomic<float>& stored_peak, float peak)
	{
		auto previous = stored_peak.load(std::memory_order_relaxed);

		while (peak > previous && !stored_peak.compare_exchange_weak(previous, peak, std::memory_order_relaxed)) {
		}
	}
}

float fader_gain(float decibels)
{
	return decibels <= SILENT_DB ? 0.0f : std::pow(10.0f, decibels / 20.0f);
}

float fader_position(float decibels)
{
	return std::pow((std::clamp(decibels, SILENT_DB, LOUDEST_FADER_DB) - SILENT_DB) / (LOUDEST_FADER_DB - SILENT_DB), FADER_SKEW);
}

float fader_level(float position)
{
	return SILENT_DB + (LOUDEST_FADER_DB - SILENT_DB) * std::pow(std::clamp(position, 0.0f, 1.0f), 1.0f / FADER_SKEW);
}

float fade_gain(float progress)
{
	return std::sin(std::clamp(progress, 0.0f, 1.0f) * std::numbers::pi_v<float> / 2.0f);
}

float clip_fade_gain(std::int64_t position, std::int64_t length, std::int64_t fade_in, std::int64_t fade_out)
{
	auto gain = 1.0f;

	if (position < fade_in)
		gain *= fade_gain((float) position / (float) fade_in);

	if (length - 1 - position < fade_out)
		gain *= fade_gain((float) (length - 1 - position) / (float) fade_out);

	return gain;
}

StereoGains mono_pan_gains(float pan)
{
	const auto angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * std::numbers::pi_v<float> / 4.0f;
	return {std::cos(angle), std::sin(angle)};
}

StereoGains stereo_balance_gains(float pan)
{
	const auto clamped = std::clamp(pan, -1.0f, 1.0f);
	return {std::min(1.0f, 1.0f - clamped), std::min(1.0f, 1.0f + clamped)};
}

StereoGains pan_gains(float pan, int channels)
{
	return channels == 1 ? mono_pan_gains(pan) : stereo_balance_gains(pan);
}

void LevelMeter::measure(const float* const* channels, int channel_count, int sample_count)
{
	for (int channel = 0; channel < CHANNELS && channel < channel_count; ++channel) {
		const auto range = juce::FloatVectorOperations::findMinAndMax(channels[channel], sample_count);
		raise_to(peaks[(size_t) channel], std::max(-range.getStart(), range.getEnd()));
	}
}

float LevelMeter::take_peak(int channel)
{
	return peaks[(size_t) channel].exchange(0.0f, std::memory_order_relaxed);
}

void ReductionMeter::measure(float decibels)
{
	raise_to(peak, decibels);
}
