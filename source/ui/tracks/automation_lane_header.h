#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

class AutomationLaneHeader : public juce::Component
{
public:
	AutomationLaneHeader(AppContext& context, TrackId track, const ParameterAddress& address);

	void show(juce::Colour track_colour);
	void show_value();
	void paint(juce::Graphics& graphics) override;
	void resized() override;

private:
	void choose_parameter(juce::Component& target, const std::function<void(const ParameterAddress&)>& on_choose);

	AppContext& context;
	const TrackId track;
	const ParameterAddress address;
	juce::Colour colour;
	juce::TextButton parameter_button;
	juce::TextButton add_button{"+"};
	juce::TextButton hide_button;
	juce::Label value;
};
