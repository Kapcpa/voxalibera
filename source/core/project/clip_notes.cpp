#include "core/project/clip_notes.h"

#include "core/audio/drum_events.h"

#include <algorithm>

ClipNotes clip_notes(const Track& rack, const PatternClip& clip)
{
	ClipNotes result;
	const auto pattern = std::ranges::find(rack.patterns, clip.pattern, &Pattern::id);

	if (pattern == rack.patterns.end() || pattern->length <= 0)
		return result;

	for (const auto& sound : rack.sounds) {
		const auto plays = [&](const Note& note) { return note.pitch == sound.sample.pitch && note.position < pattern->length; };

		if (std::ranges::none_of(pattern->notes, plays))
			continue;

		for (auto pass = -clip.offset; pass < clip.length; pass += pattern->length)
			for (const auto& note : pattern->notes) {
				if (!plays(note) || pass + note.position < 0 || pass + note.position >= clip.length)
					continue;

				for (int repeat = 0; repeat < note.repeats; ++repeat) {
					const auto start = std::max<std::int64_t>(0, pass + repeat_position(note, repeat, pattern->swing));

					if (repeat == 0 || start < clip.length)
						result.notes.push_back({start, std::min(note.length / note.repeats, clip.length - start), result.rows, note.velocity_of(repeat)});
				}
			}

		++result.rows;
	}

	return result;
}

ClipNotes clip_notes(const MidiClip& clip)
{
	ClipNotes result;
	auto lowest = Note::MAX_PITCH;
	auto highest = 0;

	for (const auto& note : clip.notes) {
		lowest = std::min(lowest, note.pitch);
		highest = std::max(highest, note.pitch);
	}

	for (const auto& note : clip.notes)
		if (clip.plays(note))
			result.notes.push_back({note.position - clip.offset, clip.end_of(note) - note.position, highest - note.pitch, (float) clip.velocity_of(note) / MidiClip::MAX_VELOCITY});

	result.rows = std::max(0, highest - lowest + 1);
	return result;
}
