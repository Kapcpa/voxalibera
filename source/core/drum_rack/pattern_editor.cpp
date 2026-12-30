#include "core/drum_rack/pattern_editor.h"

#include <algorithm>
#include <limits>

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

	const Pattern* pattern_before(const Track& rack, std::int64_t tick)
	{
		const PatternClip* nearest = nullptr;

		for (const auto& clip : rack.pattern_clips)
			if (clip.start <= tick && (nearest == nullptr || clip.start > nearest->start))
				nearest = &clip;

		if (rack.patterns.empty())
			return nullptr;

		const auto found = nearest == nullptr ? rack.patterns.begin() : std::ranges::find(rack.patterns, nearest->pattern, &Pattern::id);
		return found == rack.patterns.end() ? nullptr : &*found;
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

Pattern PatternEditor::empty_pattern(const Track& rack) const
{
	Pattern pattern;
	pattern.name = free_name(rack);
	pattern.length = ticks_per_bar(project.tempo.signature);
	return pattern;
}

void PatternEditor::add_clip(TrackId rack_id, std::int64_t tick)
{
	const auto* rack = project.find_track(rack_id);

	if (rack == nullptr || rack->kind != TrackKind::drum_rack)
		return;

	if (const auto* pattern = pattern_before(*rack, tick))
		add_clip(rack_id, pattern->id, tick);
	else
		add_clip_of_new_pattern(rack_id, tick);
}

void PatternEditor::add_clip(TrackId rack_id, PatternId pattern_id, std::int64_t tick)
{
	const auto* rack = project.find_track(rack_id);
	const auto* pattern = project.find_pattern(pattern_id);

	if (rack == nullptr || pattern == nullptr)
		return;

	auto edit = edits.begin("Add Pattern Clip");
	place_clip(edit, *rack, *pattern, tick);
}

void PatternEditor::add_clip_of_new_pattern(TrackId rack_id, std::int64_t tick)
{
	const auto* rack = project.find_track(rack_id);

	if (rack == nullptr || rack->kind != TrackKind::drum_rack)
		return;

	auto edit = edits.begin("New Pattern");
	const auto id = edit.add_pattern(rack_id, empty_pattern(*rack), rack->patterns.size());
	place_clip(edit, *project.find_track(rack_id), *project.find_pattern(id), tick);
}

void PatternEditor::place_clip(Edit& edit, const Track& rack, const Pattern& pattern, std::int64_t tick)
{
	const auto bar = ticks_per_bar(project.tempo.signature);
	auto start = tick / bar * bar;
	auto end = std::numeric_limits<std::int64_t>::max();

	for (const auto& clip : rack.pattern_clips) {
		if (clip.end() <= tick)
			start = std::max(start, clip.end());

		if (clip.start > tick)
			end = std::min(end, clip.start);
	}

	PatternClip clip;
	clip.pattern = pattern.id;
	clip.start = start;
	clip.length = std::min(pattern.length, end - start);
	selection.select_only(edit.add_pattern_clip(rack.id, clip));
}

void PatternEditor::use_pattern(ClipId id, PatternId pattern)
{
	const auto* clip = project.find_pattern_clip(id);

	if (clip == nullptr || clip->pattern == pattern || project.find_pattern(pattern) == nullptr || project.find_track_of(pattern) != project.find_track_of(clip->pattern))
		return;

	auto edit = edits.begin("Change Pattern");
	edit.set(id, &PatternClip::offset, wrapped(clip->offset, project.find_pattern(pattern)->length));
	edit.set(id, &PatternClip::pattern, pattern);
}

void PatternEditor::switch_to_added(const juce::String& action_name, ClipId id, Pattern pattern)
{
	const auto* clip = project.find_pattern_clip(id);

	if (clip == nullptr)
		return;

	const auto offset = wrapped(clip->offset, pattern.length);
	const auto* rack = project.find_track_of(clip->pattern);
	auto edit = edits.begin(action_name);
	const auto added = edit.add_pattern(rack->id, std::move(pattern), rack->patterns.size());
	edit.set(id, &PatternClip::offset, offset);
	edit.set(id, &PatternClip::pattern, added);
}

void PatternEditor::use_new_pattern(ClipId id)
{
	if (const auto* clip = project.find_pattern_clip(id))
		switch_to_added("New Pattern", id, empty_pattern(*project.find_track_of(clip->pattern)));
}

void PatternEditor::use_copy_of_pattern(ClipId id)
{
	const auto* clip = project.find_pattern_clip(id);

	if (clip == nullptr)
		return;

	auto copy = *project.find_pattern(clip->pattern);
	copy.name = free_name(*project.find_track_of(clip->pattern));
	switch_to_added("Copy Pattern", id, std::move(copy));
}

void PatternEditor::set_clip_start(ClipId id, std::int64_t tick)
{
	const auto* clip = project.find_pattern_clip(id);

	if (clip == nullptr)
		return;

	const auto start = std::max<std::int64_t>(0, std::min(tick, clip->end() - MIN_CLIP_LENGTH));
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

	const auto length = std::max(MIN_CLIP_LENGTH, tick - clip->start);

	if (length != clip->length)
		edits.begin("Pattern Clip Length", "pattern-end:" + juce::String(id.value)).set(id, &PatternClip::length, length);
}
