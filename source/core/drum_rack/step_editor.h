#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

#include <array>
#include <functional>
#include <optional>

constexpr std::int64_t STEP_TICKS = TICKS_PER_BEAT / 4;

struct StepGrid
{
	GridDivision division = GridDivision::sixteenth;
	bool triplets = false;

	bool operator==(const StepGrid&) const = default;
};

inline constexpr std::array<StepGrid, 7> STEP_GRIDS{{
	{GridDivision::quarter, false},
	{GridDivision::eighth, false},
	{GridDivision::eighth, true},
	{GridDivision::sixteenth, false},
	{GridDivision::sixteenth, true},
	{GridDivision::thirty_second, false},
	{GridDivision::thirty_second, true},
}};

struct StepCell
{
	std::int64_t start = 0;
	std::int64_t length = 0;

	std::int64_t end() const { return start + length; }
	bool operator==(const StepCell&) const = default;
};

std::int64_t step_length(const StepGrid& grid, const TimeSignature& signature);
std::vector<StepCell> step_cells(const Pattern& pattern, int pitch, const TimeSignature& signature);
std::optional<std::int64_t> playing_position(const Track& rack, PatternId pattern, std::int64_t tick);

class StepEditor
{
public:
	static constexpr float NEW_VELOCITY = 0.8f;
	static constexpr float MIN_VELOCITY = 0.05f;

	StepEditor(Project& project, EditHistory& edits, Selection& selection);

	void begin_stroke();
	void set_step(const Step& step, bool on, std::int64_t length = STEP_TICKS);
	void remove_steps(PatternId pattern, int pitch, std::int64_t start, std::int64_t end);
	void set_velocity(const Step& step, float velocity);
	void set_repeat_velocity(const Step& step, int repeat, float velocity);
	void set_offset(const Step& step, float share);
	void set_repeats(const Step& step, int repeats);
	void set_selected(const juce::String& action_name, float Note::* field, float value);
	void remove_selected();
	void set_swing(PatternId pattern, float swing);
	void set_length(PatternId pattern, std::int64_t length);
	void set_grid(PatternId pattern, const StepGrid& grid);

private:
	void change_note(const Step& step, const juce::String& action_name, const juce::String& merge_key, const std::function<void(Note&)>& change);
	juce::String stroke_key(const juce::String& name) const;

	Project& project;
	EditHistory& edits;
	Selection& selection;
	int stroke = 0;
};
