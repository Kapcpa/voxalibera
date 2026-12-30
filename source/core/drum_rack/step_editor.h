#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

#include <optional>

constexpr std::int64_t STEP_TICKS = TICKS_PER_BEAT / 4;

std::optional<std::int64_t> playing_step(const Track& rack, PatternId pattern, std::int64_t tick);

class StepEditor
{
public:
	static constexpr float NEW_VELOCITY = 0.8f;
	static constexpr float MIN_VELOCITY = 0.05f;

	StepEditor(Project& project, EditHistory& edits, Selection& selection);

	void begin_stroke();
	void set_step(const Step& step, bool on);
	void set_velocity(const Step& step, float velocity);
	void set_selected(const juce::String& action_name, float Note::* field, float value);
	void remove_selected();
	void set_swing(PatternId pattern, float swing);
	void set_length(PatternId pattern, std::int64_t length);

private:
	juce::String stroke_key(const juce::String& name) const;

	Project& project;
	EditHistory& edits;
	Selection& selection;
	int stroke = 0;
};
