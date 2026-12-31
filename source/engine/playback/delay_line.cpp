#include "engine/playback/delay_line.h"

namespace
{
	constexpr int CHANNELS = 2;
}

DelayLine::DelayLine(int samples) : history(CHANNELS, samples)
{
	history.clear();
}

void DelayLine::add_to(juce::AudioBuffer<float>& destination, const juce::AudioBuffer<float>& source, int sample_count)
{
	for (int sample = 0; sample < sample_count; ++sample) {
		for (int channel = 0; channel < CHANNELS; ++channel) {
			auto& stored = history.getWritePointer(channel)[next];
			destination.getWritePointer(channel)[sample] += stored;
			stored = source.getReadPointer(channel)[sample];
		}

		next = next + 1 == length() ? 0 : next + 1;
	}
}
