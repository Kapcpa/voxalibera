#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

class DelayLine
{
public:
	explicit DelayLine(int samples);

	int length() const { return history.getNumSamples(); }
	void add_to(juce::AudioBuffer<float>& destination, const juce::AudioBuffer<float>& source, int sample_count, float gain);

private:
	juce::AudioBuffer<float> history;
	int next = 0;
};
