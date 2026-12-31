#include "core/clipboard.h"

#include "core/project/takes.h"

#include <algorithm>
#include <limits>

std::vector<CopiedClip> copies_of(const Selection& selection, const Project& project)
{
	std::vector<CopiedClip> copies;

	for (const auto id : selection.clips) {
		const auto* clip = project.find_clip(id);
		const auto* track = project.find_track_of(id);

		if (clip != nullptr && track != nullptr && !has_takes(*track))
			copies.push_back({track->id, *clip});
	}

	for (const auto& range : comp_ranges(project, selection.clips))
		for (const auto& clip : takes_in_range(*project.find_track(range.track), range.start, range.end))
			copies.push_back({range.track, clip});

	return copies;
}

std::vector<CopiedPatternClip> pattern_copies_of(const Selection& selection, const Project& project)
{
	std::vector<CopiedPatternClip> copies;

	for (const auto id : selection.clips)
		if (const auto* clip = project.find_pattern_clip(id))
			copies.push_back({project.find_track_of(clip->pattern)->id, *clip});

	return copies;
}

CopiedSpan span_of(const std::vector<CopiedClip>& clips, const std::vector<CopiedPatternClip>& pattern_clips, const Tempo& tempo, double rate)
{
	CopiedSpan span{std::numeric_limits<std::int64_t>::max(), 0};

	const auto include = [&](std::int64_t start, std::int64_t end) {
		span.start = std::min(span.start, start);
		span.end = std::max(span.end, end);
	};

	for (const auto& entry : clips)
		include(entry.clip.start, entry.clip.end());

	for (const auto& entry : pattern_clips)
		include(ticks_to_samples(entry.clip.start, tempo, rate), ticks_to_samples(entry.clip.end(), tempo, rate));

	return span;
}

void Clipboard::copy(const Selection& selection, const Project& project, double device_rate)
{
	auto copied = copies_of(selection, project);
	auto copied_patterns = pattern_copies_of(selection, project);

	if (copied.empty() && copied_patterns.empty())
		return;

	const auto rate = timeline_rate(project, device_rate);
	const auto start = span_of(copied, copied_patterns, project.tempo, rate).start;

	for (auto& entry : copied)
		entry.clip.start -= start;

	for (auto& entry : copied_patterns)
		entry.clip.start -= samples_to_ticks(start, project.tempo, rate);

	clips = std::move(copied);
	pattern_clips = std::move(copied_patterns);
}

void Clipboard::clear()
{
	clips.clear();
	pattern_clips.clear();
}
