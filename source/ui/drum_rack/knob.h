#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class NamedKnob : public juce::Component
{
public:
	explicit NamedKnob(const juce::String& text);

	void set_range(double lowest, double highest, double step, double default_value);
	void show(double value);
	void resized() override;

	juce::Slider slider{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow};

private:
	juce::Label name;
};
