#include "ui/mixer/fold_button.h"

#include "ui/theme.h"

namespace
{
	constexpr float HALF_WIDTH = 2.5f;
	constexpr float HALF_HEIGHT = 5.0f;
	constexpr float THICKNESS = 1.5f;
}

FoldButton::FoldButton() : juce::Button("Show or hide the sounds")
{
	setWantsKeyboardFocus(false);
	setTooltip(getName());
	setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void FoldButton::show(bool is_open)
{
	open = is_open;
	repaint();
}

void FoldButton::paintButton(juce::Graphics& graphics, bool is_hovered, bool)
{
	const auto centre = getLocalBounds().toFloat().getCentre();
	const auto tip = open ? -HALF_WIDTH : HALF_WIDTH;

	juce::Path chevron;
	chevron.startNewSubPath(centre.x - tip, centre.y - HALF_HEIGHT);
	chevron.lineTo(centre.x + tip, centre.y);
	chevron.lineTo(centre.x - tip, centre.y + HALF_HEIGHT);

	graphics.setColour(is_hovered ? theme::TEXT : theme::DIM_TEXT.brighter(0.5f));
	graphics.strokePath(chevron, juce::PathStrokeType(THICKNESS, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
