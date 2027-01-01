#pragma once

#include "engine/playback/note_bends.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cstdint>
#include <span>

struct NoteEvent
{
	std::int64_t start = 0;
	std::int64_t end = 0;
	int pitch = 0;
	int velocity = 0;
};

class PlayedNotes
{
public:
	static constexpr int MAX_STARTS = 512;

	void turn_wheel(const NoteBends& bends, std::int64_t position, int count, juce::MidiBuffer& events, int sample);
	void bend_voices(const NoteBends& bends, std::int64_t position, int count, juce::MidiBuffer& events, int sample);
	void play(std::span<const NoteEvent> notes, std::int64_t position, int count, juce::MidiBuffer& events, int sample, std::int64_t late_from);
	void release_into(juce::MidiBuffer& events, int sample);

private:
	static constexpr int CHANNEL = 1;
	static constexpr size_t PITCHES = 128;
	static constexpr std::int64_t SILENT = -1;
	static constexpr int WHEEL_CENTRE = 8192;

	static constexpr std::array<std::int64_t, PITCHES> silent_pitches()
	{
		std::array<std::int64_t, PITCHES> silent{};
		silent.fill(SILENT);
		return silent;
	}

	void follow_edits(std::span<const NoteEvent> notes, std::int64_t position);
	void end_note(size_t pitch, juce::MidiBuffer& events, int sample);

	std::array<std::int64_t, PITCHES> ends = silent_pitches();
	std::array<std::int64_t, PITCHES> starts{};
	std::array<int, PITCHES> voice_bends{};
	int wheel = WHEEL_CENTRE;
	std::int64_t next_position = 0;
};
