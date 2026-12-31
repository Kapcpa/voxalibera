#pragma once

#include "core/app_context.h"
#include "ui/timeline/timeline_layout.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

class AutomationLane : public juce::Component
{
public:
	AutomationLane(AppContext& context, const TimelineViewport& viewport, const ParameterAddress& address);

	void show(juce::Colour track_colour);
	void paint(juce::Graphics& graphics) override;
	void mouseDown(const juce::MouseEvent& event) override;
	void mouseDrag(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;
	void mouseMove(const juce::MouseEvent& event) override;
	void mouseExit(const juce::MouseEvent& event) override;

private:
	struct Gesture
	{
		size_t point = 0;
		bool bends = false;
		bool moved_sideways = false;
		AutomationPoint grabbed;
		juce::Point<float> grab_offset;
		juce::String key;
	};

	AutomationCurve shown_curve() const;
	float y_of(float position) const;
	float position_at(float y, const juce::ModifierKeys& modifiers) const;
	juce::Point<float> place_of(const AutomationPoint& point) const;
	std::optional<size_t> point_at(juce::Point<float> place) const;
	std::optional<size_t> line_at(float x) const;
	size_t add_point(const juce::MouseEvent& event, const juce::String& gesture_key);
	void drag_point(const juce::MouseEvent& event);
	void drag_bend(const juce::MouseEvent& event);
	void show_menu(std::optional<size_t> point);
	juce::Path line_through(const AutomationCurve& curve) const;
	void paint_points(juce::Graphics& graphics, const AutomationCurve& curve) const;
	void paint_value(juce::Graphics& graphics, const AutomationPoint& point) const;

	AppContext& context;
	TimelineLayout layout;
	const ParameterAddress address;
	juce::Colour colour;
	std::optional<Gesture> gesture;
	std::optional<size_t> hovered;
	bool added_with_last_click = false;
};
