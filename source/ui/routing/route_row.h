#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

struct RouteEntry
{
	TrackId source;
	TrackId target;
	TrackId neighbour;
	bool is_send = false;
	bool can_choose = false;
	bool can_disconnect = false;
	juce::String text;
	juce::Colour colour;
	float level_db = 0.0f;
	bool pre_fader = false;

	bool is_same_route(const RouteEntry& other) const { return source == other.source && target == other.target && neighbour == other.neighbour && is_send == other.is_send; }
};

class RouteRow : public juce::Component
{
public:
	static constexpr int HEIGHT = 24;

	RouteRow(AppContext& context, const RouteEntry& entry);

	const RouteEntry& entry() const { return shown; }
	void show(const RouteEntry& entry);
	void follow_automation();

	void paint(juce::Graphics& graphics) override;
	void mouseEnter(const juce::MouseEvent& event) override;
	void mouseMove(const juce::MouseEvent& event) override;
	void mouseExit(const juce::MouseEvent& event) override;
	void mouseDown(const juce::MouseEvent& event) override;
	void mouseDrag(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;

	std::function<void(juce::Component&)> on_choose;

private:
	juce::Rectangle<int> action_area() const;
	bool shows_disconnect() const { return hovered && shown.can_disconnect; }
	void show_menu();
	void disconnect();
	void follow();

	AppContext& context;
	RouteEntry shown;
	bool automated = false;
	bool hovered = false;
	bool action_hovered = false;
	bool action_pressed = false;
	bool dragging = false;
	double grabbed_position = 0.0;
};
