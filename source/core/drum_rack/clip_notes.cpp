#include "core/drum_rack/clip_notes.h"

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

				const auto start = pass + swung_position(note.position, pattern->swing);
				result.notes.push_back({start, std::min(note.length, clip.length - start), result.rows, note.velocity});
			}

		++result.rows;
	}

	return result;
}
