#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cstdint>
#include <optional>
#include <vector>

struct NoteBend
{
	static constexpr int WHOLE_TRACK = -1;

	int pitch = WHOLE_TRACK;
	std::int64_t start = 0;
	std::int64_t end = 0;
	float from = 0.0f;
	float to = 0.0f;

	float at(std::int64_t position) const;
};

struct NoteBends
{
	bool is_per_note() const { return wheel_range == 0; }
	const NoteBend* last_before(int pitch, std::int64_t position) const;
	int wheel_at(std::int64_t position) const;

	std::vector<NoteBend> sorted;
	int wheel_range = 0;
};

struct VoiceBend
{
	static constexpr int MESSAGE_SIZE = 6;
	static constexpr float STEPS_PER_SEMITONE = 64.0f;

	static std::optional<VoiceBend> parse(const juce::uint8* data, int size);
	void add_to(juce::MidiBuffer& events, int sample) const;

	int pitch = 0;
	int steps = 0;
};
