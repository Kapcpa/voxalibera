#include "ui/tracks/bus_section_bar.h"

#include "ui/parts/chevron.h"
#include "ui/theme.h"

namespace
{
	constexpr auto TITLE = "Buses & Master";
	constexpr float FONT_SIZE = 12.0f;
	constexpr int CHEVRON_WIDTH = 24;
}

BusSectionBar::BusSectionBar()
{
	setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void BusSectionBar::show(bool is_expanded, bool has_automation)
{
	expanded = is_expanded;
	automated = has_automation;
	repaint();
}

void BusSectionBar::paint(juce::Graphics& graphics)
{
	graphics.fillAll(hovered ? theme::WIDGET_BACKGROUND : theme::PANEL_BACKGROUND);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawRect(getLocalBounds().expanded(1, 0));

	auto area = getLocalBounds();
	const auto chevron = area.removeFromLeft(CHEVRON_WIDTH).toFloat().getCentre();
	paint_expander(graphics, chevron, expanded, automated ? theme::ACCENT : hovered ? theme::TEXT
																					: theme::DIM_TEXT);

	graphics.setColour(theme::TEXT);
	graphics.setFont(juce::FontOptions(FONT_SIZE, juce::Font::bold));
	graphics.drawText(TITLE, area, juce::Justification::centredLeft);
}

void BusSectionBar::mouseEnter(const juce::MouseEvent&)
{
	hovered = true;
	repaint();
}

void BusSectionBar::mouseExit(const juce::MouseEvent&)
{
	hovered = false;
	repaint();
}

void BusSectionBar::mouseUp(const juce::MouseEvent& event)
{
	if (getLocalBounds().contains(event.getPosition()) && on_toggle)
		on_toggle();
}
