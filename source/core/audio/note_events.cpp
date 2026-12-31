#include "core/audio/note_events.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float LOUDEST = 127.0f;
}

std::vector<NoteEvent> note_events(const std::vector<MidiClip>& clips, const Tempo& tempo, double sample_rate)
{
	std::vector<NoteEvent> events;

	for (const auto& clip : clips)
		for (const auto& note : clip.notes) {
			if (!clip.plays(note))
				continue;

			const auto to_sample = [&](std::int64_t tick) { return ticks_to_samples(clip.start - clip.offset + tick, tempo, sample_rate); };
			const auto start = to_sample(note.position);
			events.push_back({start, std::max(start + 1, to_sample(clip.end_of(note))), note.pitch, std::clamp((int) std::lround(note.velocity * LOUDEST), 1, (int) LOUDEST)});
		}

	std::ranges::stable_sort(events, {}, &NoteEvent::start);
	return events;
}
