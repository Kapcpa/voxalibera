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
