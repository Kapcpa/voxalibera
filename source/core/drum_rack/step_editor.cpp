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

std::optional<std::int64_t> playing_step(const Track& rack, PatternId id, std::int64_t tick)
{
	const auto pattern = std::ranges::find(rack.patterns, id, &Pattern::id);
	const auto clip = std::ranges::find_if(rack.pattern_clips, [&](const PatternClip& candidate) { return candidate.pattern == id && tick >= candidate.start && tick < candidate.end(); });

	if (pattern == rack.patterns.end() || clip == rack.pattern_clips.end() || pattern->length <= 0)
		return std::nullopt;

	const auto position = (tick - clip->start + clip->offset) % pattern->length;
	const auto step = position / STEP_TICKS * STEP_TICKS;
	const auto next = step + STEP_TICKS;

	if (position < swung_position(step, pattern->swing))
		return step - STEP_TICKS;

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

void StepEditor::set_step(const Step& step, bool on)
{
	const auto* pattern = project.find_pattern(step.pattern);

	if (pattern == nullptr || (find_note(project, step) != nullptr) == on)
		return;

	auto notes = pattern->notes;

	if (on) {
		notes.push_back({step.position, STEP_TICKS, step.pitch, NEW_VELOCITY});
		std::ranges::stable_sort(notes, {}, &Note::position);
	} else {
		std::erase_if(notes, [&](const Note& note) { return is_at(note, step); });
	}

	edits.begin(on ? "Add Steps" : "Remove Steps", stroke_key("steps")).set(step.pattern, &Pattern::notes, notes);
}

void StepEditor::set_velocity(const Step& step, float velocity)
{
	const auto* note = find_note(project, step);
	velocity = std::clamp(velocity, MIN_VELOCITY, 1.0f);

	if (note == nullptr || juce::exactlyEqual(note->velocity, velocity))
		return;

	auto notes = project.find_pattern(step.pattern)->notes;
	std::ranges::find_if(notes, [&](const Note& candidate) { return is_at(candidate, step); })->velocity = velocity;
	edits.begin("Step Velocity", stroke_key("velocity")).set(step.pattern, &Pattern::notes, notes);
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
