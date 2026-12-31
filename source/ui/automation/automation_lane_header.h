#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

class AutomationLaneHeader : public juce::Component
{
public:
	static constexpr int INDENT = 18;
	static constexpr int PADDING = 8;

	static void paint_background(juce::Graphics& graphics, juce::Rectangle<int> bounds, juce::Colour track_colour);

	AutomationLaneHeader(AppContext& context, TrackId track, const ParameterAddress& address);

	void show(juce::Colour track_colour);
	void show_value();
	void paint(juce::Graphics& graphics) override;
	void resized() override;

private:
	AppContext& context;
	const TrackId track;
	const ParameterAddress address;
	juce::Colour colour;
	juce::TextButton parameter_button;
	juce::TextButton remove_button;
	juce::Label value;
};
