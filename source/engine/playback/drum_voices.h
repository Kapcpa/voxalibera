#pragma once

#include "engine/files/resampler.h"
#include "engine/playback/levels.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

struct SampleData
{
	static constexpr int PADDING = ResamplingKernel::MAX_TAPS;

	SampleData(const juce::AudioBuffer<float>& audio, double sample_rate);

	const float* channel(int index) const { return padded.getReadPointer(std::min(index, padded.getNumChannels() - 1), PADDING); }

	juce::AudioBuffer<float> padded;
	int length = 0;
	double rate = 0.0;
};

class PitchKernels
{
public:
	static constexpr double MAX_STEP = 8.0;

	explicit PitchKernels(int taps);

	const ResamplingKernel& for_step(double step) const;

private:
	std::vector<ResamplingKernel> kernels;
};

struct DrumEvent
{
	std::int64_t position = 0;
	bool is_hit = false;
	double step = 1.0;
	StereoGains gains{};
	float decay_per_sample = 1.0f;
};

class DrumVoices
{
public:
	static constexpr int CUT_SAMPLES = 128;

	DrumVoices(std::shared_ptr<const SampleData> sample, std::shared_ptr<const PitchKernels> kernels);

	void render(std::span<const DrumEvent> events, std::int64_t position, juce::AudioBuffer<float>& target, int offset, int count);
	void ring(juce::AudioBuffer<float>& target, int offset, int count);
	void cut();
	void strike(const DrumEvent& event);
	const std::shared_ptr<const SampleData>& sample_data() const { return sample; }

private:
	struct Voice
	{
		bool active = false;
		double position = 0.0;
		double step = 1.0;
		StereoGains gains;
		float level = 1.0f;
		float decay_per_sample = 1.0f;
		int cut_remaining = 0;
	};

	static constexpr size_t VOICES = 4;

	void hit(const DrumEvent& event);
	void add_voice(Voice& voice, juce::AudioBuffer<float>& target, int offset, int count) const;
	void read(const Voice& voice, int channel, float* destination, int count) const;

	std::shared_ptr<const SampleData> sample;
	std::shared_ptr<const PitchKernels> kernels;
	std::array<Voice, VOICES> voices;
	size_t next_voice = 0;
};
