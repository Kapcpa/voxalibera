#pragma once

#include "core/project/model.h"

#include <juce_gui_basics/juce_gui_basics.h>

class BusesRow : public juce::TextButton
{
public:
	BusesRow();

	void show(const Project& project);
	void paintButton(juce::Graphics& graphics, bool is_hovered, bool is_down) override;

private:
	bool expanded = false;
	bool hides_automation = false;
};
