#include "ui/plugins/effect_controls.h"

#include "ui/theme.h"

namespace
{
	constexpr float TITLE_FONT_SIZE = 15.0f;
	constexpr float NAME_FONT_SIZE = 12.0f;
	constexpr float PANEL_CORNER_RADIUS = 6.0f;
}

void style_control_name(juce::Label& label, const juce::String& text)
{
	label.setText(text, juce::dontSendNotification);
	label.setFont(juce::FontOptions(NAME_FONT_SIZE, juce::Font::bold));
	label.setColour(juce::Label::textColourId, theme::DIM_TEXT.brighter(0.5f));
}

void style_knob(juce::Slider& slider, const BuiltinParameterInfo& info)
{
	slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
	slider.setRange(info.minimum, info.maximum);

	if (info.centre)
		slider.setSkewFactorFromMidPoint(*info.centre);

	slider.setDoubleClickReturnValue(true, info.default_value);
	slider.setNumDecimalPlacesToDisplay(info.decimals);
	slider.setTextValueSuffix(info.unit.isEmpty() ? juce::String() : " " + info.unit);
	slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, effect_layout::KNOB_WIDTH, effect_layout::VALUE_HEIGHT);
	slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
	slider.setScrollWheelEnabled(false);
}

void paint_effect_header(juce::Graphics& graphics, juce::Rectangle<int> area, const juce::String& title)
{
	graphics.setColour(theme::PANEL_BACKGROUND);
	graphics.fillRect(area);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawHorizontalLine(area.getBottom() - 1, (float) area.getX(), (float) area.getRight());
	graphics.setColour(theme::TEXT);
	graphics.setFont(juce::FontOptions(TITLE_FONT_SIZE, juce::Font::bold));
	graphics.drawText(title, area.reduced(effect_layout::PADDING, 0), juce::Justification::centredLeft, true);
}

void paint_effect_panel(juce::Graphics& graphics, juce::Rectangle<int> area)
{
	graphics.setColour(theme::PANEL_BACKGROUND);
	graphics.fillRoundedRectangle(area.toFloat(), PANEL_CORNER_RADIUS);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawRoundedRectangle(area.toFloat(), PANEL_CORNER_RADIUS, 1.0f);
}
