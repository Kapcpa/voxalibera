#pragma once

#include "core/project/model.h"

#include <juce_gui_basics/juce_gui_basics.h>

class BusesButton : public juce::TextButton
{
public:
	BusesButton();

	void show(const Project& project);
	void paintButton(juce::Graphics& graphics, bool is_hovered, bool is_down) override;

private:
	bool hides_automation = false;
};
