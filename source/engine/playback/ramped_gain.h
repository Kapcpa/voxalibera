#pragma once

struct GainSpan
{
	float from = 1.0f;
	float to = 1.0f;
};

class RampedGain
{
public:
	static constexpr int GLIDE_SAMPLES = 1024;

	GainSpan glide_to(float wanted, int sample_count);
	GainSpan follow(float wanted);

private:
	void start_at(float wanted);

	float target = 1.0f;
	float current = 1.0f;
	int remaining = 0;
	bool started = false;
};

struct StereoRampedGain
{
	RampedGain left;
	RampedGain right;
};
