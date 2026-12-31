#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <bitset>
#include <span>

class HeldKeys
{
public:
	void follow(std::span<const juce::uint8> message);
	void release_into(juce::MidiBuffer& events, int sample);
	bool none() const { return keys.none(); }

private:
	static constexpr size_t CHANNELS = 16;
	static constexpr size_t PITCHES = 128;

	void forget_channel(size_t channel);

	std::bitset<CHANNELS * PITCHES> keys;
	std::bitset<CHANNELS> used_channels;
};
