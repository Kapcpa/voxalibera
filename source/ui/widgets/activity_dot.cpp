#include "ui/widgets/activity_dot.h"

#include "ui/theme.h"

namespace
{
	constexpr float DIAMETER = 7.0f;
}

ActivityDot::ActivityDot()
{
	setInterceptsMouseClicks(false, false);
}

void ActivityDot::show(bool active)
{
	if (active == lit)
		return;

	lit = active;
	repaint();
}

void ActivityDot::paint(juce::Graphics& graphics)
{
	graphics.setColour(lit ? theme::ACCENT : theme::PANEL_BORDER);
	graphics.fillEllipse(getLocalBounds().toFloat().withSizeKeepingCentre(DIAMETER, DIAMETER));
}
