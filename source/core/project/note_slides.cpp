#include "core/project/note_slides.h"

#include <algorithm>
#include <cmath>

float NoteSlide::at(std::int64_t position) const
{
	if (position >= end)
		return to;

	return from + (to - from) * (float) std::max<std::int64_t>(0, position - start) / (float) (end - start);
}

std::vector<NoteSlide> note_slides(const MidiClip& clip)
{
	std::vector<NoteSlide> slides;

	for (const auto& slide : clip.notes) {
		if (!slide.is_slide || !clip.plays(slide))
			continue;

		const Note* nearest = nullptr;
		auto nearest_bend = 0.0f;
		auto nearest_distance = 0.0f;

		for (const auto& note : clip.notes) {
			if (note.is_slide || !clip.plays(note) || note.position > slide.position || clip.end_of(note) <= slide.position)
				continue;

			const auto last = std::ranges::find(slides.rbegin(), slides.rend(), note.id, &NoteSlide::note);

			if (last != slides.rend() && last->start == slide.position)
				continue;

			const auto bend = last != slides.rend() ? last->at(slide.position) : 0.0f;
			const auto distance = std::abs((float) (slide.pitch - note.pitch) - bend);

			if (nearest == nullptr || distance < nearest_distance) {
				nearest = &note;
				nearest_bend = bend;
				nearest_distance = distance;
			}
		}

		if (nearest == nullptr)
			continue;

		if (const auto last = std::ranges::find(slides.rbegin(), slides.rend(), nearest->id, &NoteSlide::note); last != slides.rend() && last->end > slide.position) {
			last->end = slide.position;
			last->to = nearest_bend;
		}

		slides.push_back({nearest->id, slide.id, nearest->pitch, slide.position, slide.end(), nearest_bend, (float) (slide.pitch - nearest->pitch)});
	}

	return slides;
}
