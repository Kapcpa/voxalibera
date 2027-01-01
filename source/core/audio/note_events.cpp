#include "core/audio/note_events.h"

#include "core/project/note_slides.h"

#include <algorithm>
#include <tuple>

namespace
{
	std::int64_t sample_of(const MidiClip& clip, std::int64_t tick, const Tempo& tempo, double sample_rate)
	{
		return ticks_to_samples(clip.start - clip.offset + tick, tempo, sample_rate);
	}

	void bend_whole_track(std::vector<NoteBend>& bends, const std::vector<std::int64_t>& note_starts)
	{
		std::ranges::stable_sort(bends, {}, &NoteBend::start);
		std::vector<NoteBend> joined;
		auto next_note = note_starts.begin();

		const auto cut = [&joined](std::int64_t position) {
			if (joined.empty())
				return 0.0f;

			auto& last = joined.back();
			const auto value = last.at(position);

			if (last.end > position) {
				last.end = position;
				last.to = value;
			}

			return value;
		};

		const auto reset_until = [&](auto is_before) {
			for (; next_note != note_starts.end() && is_before(*next_note); ++next_note)
				if (!joined.empty() && joined.back().start < *next_note) {
					cut(*next_note);
					joined.push_back({NoteBend::WHOLE_TRACK, *next_note, *next_note, 0.0f, 0.0f});
				}
		};

		for (auto bend : bends) {
			reset_until([&](std::int64_t start) { return start <= bend.start; });
			bend.pitch = NoteBend::WHOLE_TRACK;
			bend.from = cut(bend.start);
			joined.push_back(bend);
		}

		reset_until([](std::int64_t) { return true; });
		bends = std::move(joined);
	}
}

std::vector<NoteEvent> note_events(const std::vector<MidiClip>& clips, const Tempo& tempo, double sample_rate)
{
	std::vector<NoteEvent> events;

	for (const auto& clip : clips) {
		if (!clip.active)
			continue;

		for (const auto& note : clip.notes) {
			if (note.is_slide || !clip.plays(note))
				continue;

			const auto to_sample = [&](std::int64_t tick) { return sample_of(clip, tick, tempo, sample_rate); };
			const auto start = to_sample(note.position);
			events.push_back({start, std::max(start + 1, to_sample(clip.end_of(note))), note.pitch, clip.velocity_of(note)});
		}
	}

	std::ranges::stable_sort(events, {}, &NoteEvent::start);
	return events;
}

NoteBends note_bends(const std::vector<MidiClip>& clips, const Tempo& tempo, double sample_rate, int wheel_range)
{
	NoteBends bends{{}, wheel_range};
	std::vector<std::int64_t> note_starts;

	for (const auto& clip : clips) {
		if (!clip.active)
			continue;

		for (const auto& slide : note_slides(clip))
			bends.sorted.push_back({slide.note_pitch, sample_of(clip, slide.start, tempo, sample_rate), sample_of(clip, slide.end, tempo, sample_rate), slide.from, slide.to});

		for (const auto& note : clip.notes)
			if (!note.is_slide && clip.plays(note))
				note_starts.push_back(sample_of(clip, note.position, tempo, sample_rate));
	}

	if (bends.is_per_note()) {
		std::ranges::stable_sort(bends.sorted, {}, [](const NoteBend& bend) { return std::tuple(bend.pitch, bend.start); });
		return bends;
	}

	std::ranges::sort(note_starts);
	bend_whole_track(bends.sorted, note_starts);
	return bends;
}
