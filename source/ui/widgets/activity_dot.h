#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class ActivityDot : public juce::Component
{
public:
	ActivityDot();

	void show(bool active);
	void paint(juce::Graphics& graphics) override;

private:
	bool lit = false;
};
