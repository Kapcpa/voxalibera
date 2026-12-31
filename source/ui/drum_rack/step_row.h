#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

enum class StepMode
{
	steps,
	repeat,
	offset,
};

class StepRow : public juce::Component
{
public:
	explicit StepRow(AppContext& context);

	void show(const Pattern* pattern, const Track& sound, StepMode mode);
	void show_playing(std::optional<std::int64_t> position);

	void paint(juce::Graphics& graphics) override;
	void mouseDown(const juce::MouseEvent& event) override;
	void mouseDrag(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;

private:
	enum class GestureKind
	{
		undecided,
		paint,
		velocity,
		repeat,
		offset,
	};

	struct StepValue
	{
		Step step;
		float value = 0.0f;
	};

	struct Gesture
	{
		GestureKind kind = GestureKind::undecided;
		Step step;
		bool turns_on = false;
		int repeats = 1;
		StepCell reached;
		std::optional<int> repeat;
		std::vector<StepValue> held;
	};

	const Pattern* find_pattern() const;
	const StepCell& cell_of(std::int64_t position) const;
	std::int64_t shown_length(const Note& note) const;
	StepCell shown_span(const Note& note) const;
	juce::Rectangle<float> area_of(std::int64_t start, std::int64_t length) const;
	std::int64_t tick_at(float x) const;
	const Note* note_at(float x) const;
	Step step_at(std::int64_t position) const { return {pattern, pitch, position}; }
	void paint_cells(juce::Graphics& graphics) const;
	void paint_note(juce::Graphics& graphics, const Note& note) const;
	void paint_value(juce::Graphics& graphics) const;
	void choose_kind(const juce::MouseEvent& event);
	void paint_cells_to(const StepCell& cell);
	float value_of(const Note& note) const;
	void hold_values(const Note& note, float x);
	void change_velocities(float change);
	void change_offsets(float change);
	void change_repeats_to(const StepCell& cell, int distance);

	AppContext& context;
	PatternId pattern;
	std::int64_t length = 0;
	float swing = Pattern::NO_SWING;
	std::vector<StepCell> cells;
	int pitch = 0;
	StepMode mode = StepMode::steps;
	juce::Colour colour;
	std::optional<StepCell> playing;
	std::optional<Gesture> gesture;
};
