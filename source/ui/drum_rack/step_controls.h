#pragma once

#include "core/app_context.h"
#include "ui/drum_rack/knob.h"

#include <juce_gui_basics/juce_gui_basics.h>

class StepControls : public juce::Component
{
public:
	explicit StepControls(AppContext& context);

	void show(const Track& rack);
	void paint(juce::Graphics& graphics) override;
	void resized() override;

private:
	AppContext& context;
	juce::Label title;
	NamedKnob pan{"Pan"};
	NamedKnob tune{"Tune"};
	NamedKnob decay{"Decay"};
	juce::Label hint;
};
