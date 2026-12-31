#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

class StepRow : public juce::Component
{
public:
	explicit StepRow(AppContext& context);

	void show(const Pattern* pattern, const Track& sound);
	void show_playing(std::optional<std::int64_t> step);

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
	};

	struct Gesture
	{
		GestureKind kind = GestureKind::undecided;
		Step step;
		bool was_on = false;
		float velocity = 0.0f;
		std::int64_t painted_to = 0;
	};

	int step_count() const;
	juce::Rectangle<float> step_area(std::int64_t position) const;
	std::int64_t position_at(float x) const;
	Step step_at(std::int64_t position) const { return {pattern, pitch, position}; }
	void paint_step(juce::Graphics& graphics, std::int64_t position) const;
	void paint_velocity(juce::Graphics& graphics) const;
	void paint_steps_to(std::int64_t position);

	AppContext& context;
	PatternId pattern;
	std::int64_t length = 0;
	int pitch = 0;
	juce::Colour colour;
	std::optional<std::int64_t> playing;
	std::optional<Gesture> gesture;
};
