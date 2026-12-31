#include "core/drum_rack/step_editor.h"

#include "core/audio/drum_events.h"

#include <algorithm>

namespace
{
	bool is_at(const Note& note, const Step& step)
	{
		return note.pitch == step.pitch && note.position == step.position;
	}

	std::int64_t room_after(const Track& rack, const PatternClip& clip)
	{
		auto room = std::numeric_limits<std::int64_t>::max();

		for (const auto& other : rack.pattern_clips)
			if (other.start > clip.start)
				room = std::min(room, other.start - clip.start);

		return room;
	}
}

std::int64_t step_length(const Pattern& pattern, const TimeSignature& signature)
{
	Grid grid;
	grid.adaptive = false;
	grid.division = pattern.division;
	grid.triplets = pattern.triplets;
	return grid_step_ticks(grid, signature, 0.0);
}

std::optional<std::int64_t> playing_step(const Track& rack, PatternId id, const TimeSignature& signature, std::int64_t tick)
{
	const auto pattern = std::ranges::find(rack.patterns, id, &Pattern::id);
	const auto clip = std::ranges::find_if(rack.pattern_clips, [&](const PatternClip& candidate) { return candidate.pattern == id && tick >= candidate.start && tick < candidate.end(); });

	if (pattern == rack.patterns.end() || clip == rack.pattern_clips.end() || pattern->length <= 0)
		return std::nullopt;

	const auto position = (tick - clip->start + clip->offset) % pattern->length;
	const auto length = step_length(*pattern, signature);
	const auto step = position / length * length;
	const auto next = step + length;

	if (position < swung_position(step, pattern->swing))
		return step - length;

	return next < pattern->length && position >= swung_position(next, pattern->swing) ? next : step;
}

StepEditor::StepEditor(Project& project, EditHistory& edits, Selection& selection) : project(project), edits(edits), selection(selection)
{
}

void StepEditor::begin_stroke()
{
	++stroke;
}

juce::String StepEditor::stroke_key(const juce::String& name) const
{
	return name + ":" + juce::String(stroke);
}

void StepEditor::set_step(const Step& step, bool on, std::int64_t length)
{
	const auto* pattern = project.find_pattern(step.pattern);

	if (pattern == nullptr || (find_note(project, step) != nullptr) == on)
		return;

	auto notes = pattern->notes;

	if (on) {
		notes.push_back({step.position, length, step.pitch, NEW_VELOCITY});
		std::ranges::stable_sort(notes, {}, &Note::position);
	} else {
		std::erase_if(notes, [&](const Note& note) { return is_at(note, step); });
	}

	edits.begin(on ? "Add Steps" : "Remove Steps", stroke_key("steps")).set(step.pattern, &Pattern::notes, notes);
}

void StepEditor::remove_steps(PatternId id, int pitch, std::int64_t start, std::int64_t end)
{
	const auto* pattern = project.find_pattern(id);

	if (pattern == nullptr)
		return;

	auto notes = pattern->notes;

	if (std::erase_if(notes, [&](const Note& note) { return note.pitch == pitch && note.position >= start && note.position < end; }) > 0)
		edits.begin("Remove Steps", stroke_key("steps")).set(id, &Pattern::notes, notes);
}

void StepEditor::change_note(const Step& step, const juce::String& action_name, const juce::String& merge_key, const std::function<void(Note&)>& change)
{
	const auto* pattern = project.find_pattern(step.pattern);

	if (pattern == nullptr)
		return;

	auto notes = pattern->notes;
	const auto note = std::ranges::find_if(notes, [&](const Note& candidate) { return is_at(candidate, step); });

	if (note == notes.end())
		return;

	change(*note);

	if (notes != pattern->notes)
		edits.begin(action_name, stroke_key(merge_key)).set(step.pattern, &Pattern::notes, notes);
}

void StepEditor::set_velocity(const Step& step, float velocity)
{
	change_note(step, "Step Velocity", "velocity", [&](Note& note) { note.velocity = std::clamp(velocity, MIN_VELOCITY, 1.0f); });
}

void StepEditor::set_repeats(const Step& step, int repeats)
{
	change_note(step, "Step Repeat", "repeat", [&](Note& note) { note.repeats = std::clamp(repeats, 1, Note::MAX_REPEATS); });
}

void StepEditor::set_grid(PatternId id, GridDivision division, bool triplets)
{
	auto* pattern = project.find_pattern(id);

	if (pattern == nullptr || (pattern->division == division && pattern->triplets == triplets))
		return;

	pattern->division = division;
	pattern->triplets = triplets;
	edits.mark_changed_without_undo();
}

void StepEditor::set_selected(const juce::String& action_name, float Note::* field, float value)
{
	if (selection.steps.empty())
		return;

	const auto id = selection.steps.front().pattern;
	const auto* pattern = project.find_pattern(id);

	if (pattern == nullptr)
		return;

	auto notes = pattern->notes;

	for (auto& note : notes)
		if (selection.contains(Step{id, note.pitch, note.position}))
			note.*field = value;

	if (notes != pattern->notes)
		edits.begin(action_name, action_name + ":" + juce::String(selection.revision)).set(id, &Pattern::notes, notes);
}

void StepEditor::remove_selected()
{
	if (selection.steps.empty())
		return;

	const auto id = selection.steps.front().pattern;

	if (const auto* pattern = project.find_pattern(id)) {
		auto notes = pattern->notes;
		std::erase_if(notes, [&](const Note& note) { return selection.contains(Step{id, note.pitch, note.position}); });
		edits.begin(selection.steps.size() == 1 ? "Delete Step" : "Delete Steps").set(id, &Pattern::notes, notes);
	}

	selection.clear_steps();
}

void StepEditor::set_swing(PatternId id, float swing)
{
	const auto* pattern = project.find_pattern(id);
	swing = std::clamp(swing, Pattern::NO_SWING, Pattern::MAX_SWING);

	if (pattern != nullptr && !juce::exactlyEqual(pattern->swing, swing))
		edits.begin("Swing", "swing:" + juce::String(id.value)).set(id, &Pattern::swing, swing);
}

void StepEditor::set_length(PatternId id, std::int64_t length)
{
	const auto* pattern = project.find_pattern(id);

	if (pattern == nullptr || length <= 0 || pattern->length == length)
		return;

	const auto old_length = pattern->length;
	const auto rack = *project.find_track_of(id);
	auto edit = edits.begin("Pattern Length");
	edit.set(id, &Pattern::length, length);

	for (const auto& clip : rack.pattern_clips) {
		if (clip.pattern != id)
			continue;

		const auto is_whole = clip.offset == 0 && clip.length == old_length;
		const auto offset = clip.offset % length;
		const auto fitting = is_whole ? std::min(length, std::max(clip.length, room_after(rack, clip))) : clip.length;
		edit.set(clip.id, &PatternClip::offset, offset);
		edit.set(clip.id, &PatternClip::length, std::min(fitting, length - offset));
	}
}
