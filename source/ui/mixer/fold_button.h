#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class FoldButton : public juce::Button
{
public:
	static constexpr int WIDTH = 16;

	FoldButton();

	void show(bool is_open);
	void paintButton(juce::Graphics& graphics, bool is_hovered, bool is_down) override;

private:
	bool open = true;
};
