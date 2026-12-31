#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

class AutomationAddRow : public juce::Component
{
public:
	AutomationAddRow(AppContext& context, TrackId track);

	void show(juce::Colour track_colour);
	void paint(juce::Graphics& graphics) override;
	void resized() override;

private:
	juce::Colour colour;
	juce::TextButton add_button{"+ Add automation"};
};
