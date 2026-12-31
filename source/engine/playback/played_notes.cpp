#include "engine/playback/played_notes.h"

#include <algorithm>

void PlayedNotes::play(std::span<const NoteEvent> notes, std::int64_t position, int count, juce::MidiBuffer& events, int sample, std::int64_t late_from)
{
	if (position != next_position)
		release_into(events, sample);

	const auto end = position + count;
	const auto sample_at = [&](std::int64_t when) { return sample + (int) std::max<std::int64_t>(0, when - position); };
	int starts = 0;

	for (auto note = std::ranges::lower_bound(notes, std::min(position, late_from), {}, &NoteEvent::start); note != notes.end() && note->start < end && starts < MAX_STARTS; ++note) {
		if (note->end <= position)
			continue;

		const auto pitch = (size_t) note->pitch;
		end_note(pitch, events, sample_at(std::min(ends[pitch], note->start)));
		events.addEvent(juce::MidiMessage::noteOn(CHANNEL, note->pitch, (juce::uint8) note->velocity), sample_at(note->start));
		ends[pitch] = note->end;
		++starts;
	}

	for (size_t pitch = 0; pitch < PITCHES; ++pitch)
		if (ends[pitch] < end)
			end_note(pitch, events, sample_at(ends[pitch]));

	next_position = end;
}

void PlayedNotes::release_into(juce::MidiBuffer& events, int sample)
{
	for (size_t pitch = 0; pitch < PITCHES; ++pitch)
		end_note(pitch, events, sample);
}

void PlayedNotes::end_note(size_t pitch, juce::MidiBuffer& events, int sample)
{
	if (ends[pitch] == SILENT)
		return;

	events.addEvent(juce::MidiMessage::noteOff(CHANNEL, (int) pitch), sample);
	ends[pitch] = SILENT;
}
