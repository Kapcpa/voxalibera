#pragma once

#include <array>
#include <atomic>

constexpr float SILENT_DB = -60.0f;
constexpr float LOUDEST_FADER_DB = 6.0f;
constexpr float FADER_CENTRE_DB = -12.0f;

struct StereoGains
{
	float left = 1.0f;
	float right = 1.0f;
};

float fader_gain(float decibels);
float fader_position(float decibels);
float fader_level(float position);
float fade_gain(float progress);
float clip_fade_gain(std::int64_t position, std::int64_t length, std::int64_t fade_in, std::int64_t fade_out);
StereoGains mono_pan_gains(float pan);
StereoGains stereo_balance_gains(float pan);
StereoGains pan_gains(float pan, int channels);

class LevelMeter
{
public:
	static constexpr int CHANNELS = 2;

	void measure(const float* const* channels, int channel_count, int sample_count);
	float take_peak(int channel);

private:
	std::array<std::atomic<float>, CHANNELS> peaks{};
};

class ReductionMeter
{
public:
	void measure(float decibels);
	float take_peak() { return peak.exchange(0.0f, std::memory_order_relaxed); }

private:
	std::atomic<float> peak{0.0f};
};
