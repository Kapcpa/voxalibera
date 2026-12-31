#include "ui/widgets/chevron.h"

namespace
{
	constexpr float HALF_WIDTH = 5.0f;
	constexpr float HALF_HEIGHT = 2.5f;
	constexpr float THICKNESS = 1.5f;
}

void paint_expander(juce::Graphics& graphics, juce::Point<float> centre, bool expanded, juce::Colour colour)
{
	const auto tip = expanded ? -HALF_HEIGHT : HALF_HEIGHT;

	juce::Path chevron;
	chevron.startNewSubPath(centre.x - HALF_WIDTH, centre.y - tip);
	chevron.lineTo(centre.x, centre.y + tip);
	chevron.lineTo(centre.x + HALF_WIDTH, centre.y - tip);

	graphics.setColour(colour);
	graphics.strokePath(chevron, juce::PathStrokeType(THICKNESS, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
