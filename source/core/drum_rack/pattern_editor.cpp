#include "core/drum_rack/pattern_editor.h"

#include <algorithm>

namespace
{
	constexpr int LETTERS = 26;

	std::int64_t wrapped(std::int64_t offset, std::int64_t length)
	{
		return length > 0 ? (offset % length + length) % length : 0;
	}

	juce::String free_name(const Track& rack)
	{
		for (int index = 0;; ++index) {
			const auto letter = juce::String::charToString((juce::juce_wchar) ('A' + index % LETTERS));
			const auto name = index < LETTERS ? letter : letter + juce::String(index / LETTERS + 1);

			if (std::ranges::find(rack.patterns, name, &Pattern::name) == rack.patterns.end())
				return name;
		}
	}

	std::int64_t first_free_place(const Track& rack, std::int64_t start, std::int64_t length)
	{
		auto clips = rack.pattern_clips;
		std::ranges::sort(clips, {}, &PatternClip::start);

		for (const auto& clip : clips)
			if (clip.start < start + length && clip.end() > start)
				start = clip.end();

		return start;
	}
}

ClipId split_pattern_clip(Edit& edit, const Project& project, ClipId id, std::int64_t tick)
{
	const auto* clip = project.find_pattern_clip(id);

	if (clip == nullptr || tick <= clip->start || tick >= clip->end())
		return {};

	const auto left_length = tick - clip->start;
	auto right = *clip;
	right.start = tick;
	right.length = clip->length - left_length;
	right.offset = wrapped(clip->offset + left_length, project.find_pattern(clip->pattern)->length);

	edit.set(id, &PatternClip::length, left_length);
	return edit.add_pattern_clip(project.find_track_of(right.pattern)->id, right);
}

PatternEditor::PatternEditor(Project& project, EditHistory& edits, Selection& selection) : project(project), edits(edits), selection(selection)
{
}

void PatternEditor::add_to_track(PatternId id, std::int64_t tick)
{
	const auto* pattern = project.find_pattern(id);

	if (pattern == nullptr)
		return;

	const auto bar = ticks_per_bar(project.tempo.signature);
	const auto* rack = project.find_track_of(id);

	auto edit = edits.begin("Add Pattern to Track");
	edit.add_pattern_clip(rack->id, {{}, id, first_free_place(*rack, tick / bar * bar, pattern->length), 0, pattern->length});
	edit.commit();
	selection.deselect_clips();
}

PatternId PatternEditor::add_pattern(TrackId rack_id, PatternId copied)
{
	const auto* rack = project.find_track(rack_id);

	if (rack == nullptr || rack->kind != TrackKind::drum_rack)
		return {};

	Pattern pattern;
	pattern.length = ticks_per_bar(project.tempo.signature);

	if (const auto found = std::ranges::find(rack->patterns, copied, &Pattern::id); found != rack->patterns.end())
		pattern = *found;

	pattern.name = free_name(*rack);

	auto edit = edits.begin("Add Pattern");
	const auto added = edit.add_pattern(rack_id, pattern, rack->patterns.size());
	put_in_selected_clips(edit, added);
	return added;
}

void PatternEditor::use_pattern(PatternId id)
{
	if (project.find_pattern(id) == nullptr)
		return;

	auto edit = edits.begin("Change Pattern");
	put_in_selected_clips(edit, id);
}

void PatternEditor::remove_pattern(PatternId id)
{
	edits.begin("Delete Pattern").remove_pattern(id);
	selection.forget_missing(project);
}

std::optional<LoopRange> PatternEditor::loop_range(PatternId id, std::int64_t tick) const
{
	const auto* rack = std::as_const(project).find_track_of(id);

	if (rack == nullptr)
		return std::nullopt;

	const PatternClip* looped = nullptr;
	const PatternClip* chosen = nullptr;

	for (const auto& clip : rack->pattern_clips) {
		if (clip.pattern != id)
			continue;

		if (selection.contains(clip.id))
			return LoopRange{true, clip.start, clip.end()};

		const auto is_looped = project.loop.enabled && project.loop.start == clip.start && project.loop.end == clip.end();
		const auto is_under_playhead = tick >= clip.start && tick < clip.end();

		if (is_looped)
			looped = &clip;

		if (chosen == nullptr || is_under_playhead)
			chosen = &clip;
	}

	if (looped != nullptr)
		chosen = looped;

	return chosen == nullptr ? std::nullopt : std::optional(LoopRange{true, chosen->start, chosen->end()});
}

std::vector<ClipId> PatternEditor::selected_clips(TrackId rack) const
{
	std::vector<ClipId> clips;

	for (const auto& clip : project.find_track(rack)->pattern_clips)
		if (selection.contains(clip.id))
			clips.push_back(clip.id);

	return clips;
}

void PatternEditor::put_in_selected_clips(Edit& edit, PatternId id)
{
	for (const auto clip_id : selected_clips(project.find_track_of(id)->id)) {
		const auto clip = *project.find_pattern_clip(clip_id);

		if (clip.pattern == id)
			continue;

		const auto pattern_length = project.find_pattern(id)->length;
		const auto offset = wrapped(clip.offset, pattern_length);
		edit.set(clip_id, &PatternClip::pattern, id);
		edit.set(clip_id, &PatternClip::offset, offset);
		edit.set(clip_id, &PatternClip::length, std::min(clip.length, pattern_length - offset));
	}
}

void PatternEditor::set_clip_start(ClipId id, std::int64_t tick)
{
	const auto* clip = project.find_pattern_clip(id);

	if (clip == nullptr)
		return;

	const auto earliest = std::max<std::int64_t>(0, clip->start - clip->offset);
	const auto start = std::max(earliest, std::min(tick, clip->end() - MIN_CLIP_LENGTH));
	const auto moved = start - clip->start;

	if (moved == 0)
		return;

	const auto length = clip->length - moved;
	const auto offset = wrapped(clip->offset + moved, project.find_pattern(clip->pattern)->length);
	auto edit = edits.begin("Pattern Clip Start", "pattern-start:" + juce::String(id.value));
	edit.set(id, &PatternClip::start, start);
	edit.set(id, &PatternClip::offset, offset);
	edit.set(id, &PatternClip::length, length);
}

void PatternEditor::set_clip_end(ClipId id, std::int64_t tick)
{
	const auto* clip = project.find_pattern_clip(id);

	if (clip == nullptr)
		return;

	const auto longest = project.find_pattern(clip->pattern)->length - clip->offset;
	const auto length = std::min(longest, std::max(MIN_CLIP_LENGTH, tick - clip->start));

	if (length != clip->length)
		edits.begin("Pattern Clip Length", "pattern-end:" + juce::String(id.value)).set(id, &PatternClip::length, length);
}
