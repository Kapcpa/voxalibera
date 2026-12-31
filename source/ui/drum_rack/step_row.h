#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

enum class StepMode
{
	steps,
	velocity,
	repeat,
};

class StepRow : public juce::Component
{
public:
	explicit StepRow(AppContext& context);

	void show(const Pattern* pattern, const Track& sound, StepMode mode);
	void show_playing(std::optional<std::int64_t> cell);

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
	};

	struct Gesture
	{
		GestureKind kind = GestureKind::undecided;
		Step step;
		bool turns_on = false;
		float velocity = 0.0f;
		int repeats = 1;
		std::int64_t reached = 0;
	};

	const Pattern* find_pattern() const;
	std::int64_t shown_length(const Note& note) const;
	juce::Rectangle<float> area_of(std::int64_t start, std::int64_t length) const;
	std::int64_t cell_at(float x) const;
	const Note* note_at(float x) const;
	Step step_at(std::int64_t position) const { return {pattern, pitch, position}; }
	void paint_cells(juce::Graphics& graphics) const;
	void paint_note(juce::Graphics& graphics, const Note& note) const;
	void paint_value(juce::Graphics& graphics) const;
	void choose_kind(const juce::MouseEvent& event);
	void paint_cells_to(std::int64_t cell);
	void change_values_to(std::int64_t cell, int distance);

	AppContext& context;
	PatternId pattern;
	std::int64_t length = 0;
	std::int64_t cell_length = STEP_TICKS;
	int pitch = 0;
	StepMode mode = StepMode::steps;
	juce::Colour colour;
	std::optional<std::int64_t> playing;
	std::optional<Gesture> gesture;
};
