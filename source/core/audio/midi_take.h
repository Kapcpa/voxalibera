#pragma once

#include "core/project/model.h"
#include "engine/files/recording_session.h"

#include <vector>

struct MidiTakeRange
{
	std::int64_t start = 0;
	std::int64_t recorded = 0;
	std::int64_t latency = 0;
	Transport::Loop loop{};

	std::int64_t heard() const { return recorded - latency; }
};

class MidiTake
{
public:
	static constexpr std::int64_t EARLY_TICKS = TICKS_PER_BEAT / 8;

	void add(const RecordedMidiEvent& event);
	MidiClip clip(const MidiTakeRange& range, const Tempo& tempo, double sample_rate) const;

private:
	static constexpr std::int64_t HELD = -1;

	struct PlayedKey
	{
		std::int64_t start = 0;
		std::int64_t end = HELD;
		int channel = 0;
		int pitch = 0;
		float velocity = 0.0f;
	};

	void release(int channel, int pitch, std::int64_t at);
	void release_all(std::int64_t at);

	std::vector<PlayedKey> keys;
};
