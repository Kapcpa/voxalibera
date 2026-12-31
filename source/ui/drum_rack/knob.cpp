#include "ui/drum_rack/knob.h"

namespace
{
	constexpr int NAME_HEIGHT = 18;
	constexpr int VALUE_HEIGHT = 18;
	constexpr float NAME_FONT_SIZE = 12.0f;
}

NamedKnob::NamedKnob(const juce::String& text)
{
	slider.setScrollWheelEnabled(false);
	slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
	name.setText(text, juce::dontSendNotification);
	name.setFont(juce::FontOptions(NAME_FONT_SIZE));
	name.setJustificationType(juce::Justification::centred);
	addAndMakeVisible(slider);
	addAndMakeVisible(name);
}

void NamedKnob::set_range(double lowest, double highest, double step, double default_value)
{
	slider.setRange(lowest, highest, step);
	slider.setDoubleClickReturnValue(true, default_value);
}

void NamedKnob::show(double value)
{
	if (!slider.isMouseButtonDown())
		slider.setValue(value, juce::dontSendNotification);
}

void NamedKnob::resized()
{
	auto area = getLocalBounds();
	name.setBounds(area.removeFromTop(NAME_HEIGHT));
	slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, getWidth(), VALUE_HEIGHT);
	slider.setBounds(area);
}
