#pragma once

#include "engine/lock_free.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <span>

constexpr int NO_MIDI_SOURCE = -1;
constexpr int ALL_MIDI_SOURCES = 0;

struct MidiInputEvent
{
	static constexpr size_t LONGEST = 3;

	int source = ALL_MIDI_SOURCES;
	int sample = 0;
	size_t size = 0;
	std::array<juce::uint8, LONGEST> bytes{};

	bool releases_keys() const { return size == 0; }
	bool reaches(int listened_source) const { return listened_source != NO_MIDI_SOURCE && (listened_source == ALL_MIDI_SOURCES || source == ALL_MIDI_SOURCES || source == listened_source); }
	std::span<const juce::uint8> message() const { return {bytes.data(), size}; }
};

class MidiQueue
{
public:
	static constexpr size_t CAPACITY = 1024;

	bool push(int source, const juce::MidiMessage& message, double milliseconds);
	void release_keys(int source, double milliseconds);
	std::span<const MidiInputEvent> take(double now_milliseconds, int sample_count, double sample_rate);
	void clear();

	std::atomic<int> dropped{0};

private:
	struct Arrival
	{
		MidiInputEvent event;
		double milliseconds = 0.0;
	};

	bool push(const Arrival& arrival);

	juce::CriticalSection producers;
	LockFreeQueue<Arrival, CAPACITY> arrivals;
	std::array<MidiInputEvent, CAPACITY + 1> taken{};
	std::atomic<bool> release_everything{false};
};
