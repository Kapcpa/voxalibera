#include "engine/playback/played_notes.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr std::int64_t BEND_STEP_SAMPLES = 64;

	template <typename Visit>
	void at_bend_steps(std::int64_t from, std::int64_t end, const Visit& visit)
	{
		for (auto position = from; position < end; position = (position / BEND_STEP_SAMPLES + 1) * BEND_STEP_SAMPLES)
			visit(position);
	}
}

void PlayedNotes::turn_wheel(const NoteBends& bends, std::int64_t position, int count, juce::MidiBuffer& events, int sample)
{
	if (position != next_position)
		release_into(events, sample);

	const auto turn = [&](std::int64_t when) {
		const auto wanted = bends.wheel_at(when);

		if (wanted != wheel)
			events.addEvent(juce::MidiMessage::pitchWheel(CHANNEL, wanted), sample + (int) (when - position));

		wheel = wanted;
	};

	auto reached = position;

	for (const auto& bend : bends.sorted) {
		if (bend.pitch != NoteBend::WHOLE_TRACK || bend.start < position || bend.start >= position + count)
			continue;

		at_bend_steps(reached, bend.start, turn);
		reached = bend.start;
	}

	at_bend_steps(reached, position + count, turn);
}

void PlayedNotes::bend_voices(const NoteBends& bends, std::int64_t position, int count, juce::MidiBuffer& events, int sample)
{
	if (bends.sorted.empty() || !bends.is_per_note())
		return;

	for (size_t pitch = 0; pitch < PITCHES; ++pitch) {
		if (ends[pitch] == SILENT)
			continue;

		at_bend_steps(std::max(position, starts[pitch]), position + count, [&](std::int64_t when) {
			const auto* bend = bends.last_before((int) pitch, when);
			const auto semitones = bend != nullptr && bend->start >= starts[pitch] ? bend->at(when) : 0.0f;
			const auto wanted = (int) std::lround(semitones * VoiceBend::STEPS_PER_SEMITONE);

			if (wanted != voice_bends[pitch])
				VoiceBend{(int) pitch, wanted}.add_to(events, sample + (int) (when - position));

			voice_bends[pitch] = wanted;
		});
	}
}

void PlayedNotes::play(std::span<const NoteEvent> notes, std::int64_t position, int count, juce::MidiBuffer& events, int sample, std::int64_t late_from)
{
	if (position != next_position)
		release_into(events, sample);

	follow_edits(notes, position);

	const auto end = position + count;
	const auto sample_at = [&](std::int64_t when) { return sample + (int) std::max<std::int64_t>(0, when - position); };
	int started = 0;

	for (auto note = std::ranges::lower_bound(notes, std::min(position, late_from), {}, &NoteEvent::start); note != notes.end() && note->start < end && started < MAX_STARTS; ++note) {
		if (note->end <= position)
			continue;

		const auto pitch = (size_t) note->pitch;
		end_note(pitch, events, sample_at(std::min(ends[pitch], note->start)));
		events.addEvent(juce::MidiMessage::noteOn(CHANNEL, note->pitch, (juce::uint8) note->velocity), sample_at(note->start));
		starts[pitch] = note->start;
		voice_bends[pitch] = 0;
		ends[pitch] = note->end;
		++started;
	}

	for (size_t pitch = 0; pitch < PITCHES; ++pitch)
		if (ends[pitch] < end)
			end_note(pitch, events, sample_at(ends[pitch]));

	next_position = end;
}

void PlayedNotes::follow_edits(std::span<const NoteEvent> notes, std::int64_t position)
{
	for (size_t pitch = 0; pitch < PITCHES; ++pitch) {
		if (ends[pitch] == SILENT)
			continue;

		ends[pitch] = position;

		for (auto note = std::ranges::lower_bound(notes, starts[pitch], {}, &NoteEvent::start); note != notes.end() && note->start == starts[pitch]; ++note)
			if (note->pitch == (int) pitch)
				ends[pitch] = std::max(position, note->end);
	}
}

void PlayedNotes::release_into(juce::MidiBuffer& events, int sample)
{
	for (size_t pitch = 0; pitch < PITCHES; ++pitch)
		end_note(pitch, events, sample);

	if (wheel != WHEEL_CENTRE)
		events.addEvent(juce::MidiMessage::pitchWheel(CHANNEL, WHEEL_CENTRE), sample);

	wheel = WHEEL_CENTRE;
}

void PlayedNotes::end_note(size_t pitch, juce::MidiBuffer& events, int sample)
{
	if (ends[pitch] == SILENT)
		return;

	events.addEvent(juce::MidiMessage::noteOff(CHANNEL, (int) pitch), sample);
	ends[pitch] = SILENT;
}
