#include "core/clipboard.h"

#include "core/project/takes.h"

#include <algorithm>
#include <limits>

std::vector<Note> selected_notes(const Selection& selection, const Project& project)
{
	std::vector<Note> notes;

	for (const auto& selected : selection.notes)
		if (const auto* clip = project.find_midi_clip(selected.clip))
			if (const auto* note = clip->find_note(selected.note))
				notes.push_back(*note);

	return notes;
}

CopiedClips copies_of(const Selection& selection, const Project& project)
{
	CopiedClips copies;

	for (const auto id : selection.clips) {
		const auto* track = project.find_track_of(id);

		if (track != nullptr && has_takes(*track))
			continue;

		if (const auto* clip = project.find_clip(id))
			copies.clips.push_back({track->id, *clip});
		else if (const auto* midi_clip = project.find_midi_clip(id))
			copies.midi_clips.push_back({track->id, *midi_clip});
		else if (const auto* pattern_clip = project.find_pattern_clip(id))
			copies.pattern_clips.push_back({project.find_track_of(pattern_clip->pattern)->id, *pattern_clip});
	}

	for (const auto& range : comp_ranges(project, selection.clips)) {
		const auto& track = *project.find_track(range.track);

		for (const auto& clip : takes_in_range<Clip>(track, range.start, range.end))
			copies.clips.push_back({range.track, clip});

		for (const auto& clip : takes_in_range<MidiClip>(track, range.start, range.end))
			copies.midi_clips.push_back({range.track, clip});
	}

	return copies;
}

CopiedSpan span_of(const CopiedClips& copies, const Tempo& tempo, double rate)
{
	CopiedSpan span{std::numeric_limits<std::int64_t>::max(), 0};

	const auto include = [&](std::int64_t start, std::int64_t end) {
		span.start = std::min(span.start, start);
		span.end = std::max(span.end, end);
	};

	const auto include_ticks = [&](const auto& clip) { include(ticks_to_samples(clip.start, tempo, rate), ticks_to_samples(clip.end(), tempo, rate)); };

	for (const auto& entry : copies.clips)
		include(entry.clip.start, entry.clip.end());

	for (const auto& entry : copies.pattern_clips)
		include_ticks(entry.clip);

	for (const auto& entry : copies.midi_clips)
		include_ticks(entry.clip);

	return span;
}

void Clipboard::copy(const Selection& selection, const Project& project, double device_rate)
{
	auto copied = copies_of(selection, project);

	if (copied.is_empty())
		return;

	const auto rate = timeline_rate(project, device_rate);
	const auto start = span_of(copied, project.tempo, rate).start;
	const auto start_tick = samples_to_ticks(start, project.tempo, rate);

	for (auto& entry : copied.clips)
		entry.clip.start -= start;

	for (auto& entry : copied.pattern_clips)
		entry.clip.start -= start_tick;

	for (auto& entry : copied.midi_clips)
		entry.clip.start -= start_tick;

	copies = std::move(copied);
	notes.clear();
}

void Clipboard::copy_notes(const Selection& selection, const Project& project)
{
	auto copied = selected_notes(selection, project);

	if (copied.empty())
		return;

	const auto first = std::ranges::min(copied, {}, &Note::position).position;

	for (auto& note : copied)
		note.position -= first;

	notes = std::move(copied);
	copies = {};
}

void Clipboard::clear()
{
	copies = {};
	notes.clear();
}
