#include "ui/tracks/buses_row.h"

#include "core/automation/parameter_automation.h"
#include "ui/theme.h"
#include "ui/widgets/chevron.h"

#include <algorithm>

namespace
{
	constexpr auto TEXT = "Buses and master";
	constexpr float CHEVRON_MARGIN = 14.0f;
}

BusesRow::BusesRow() : juce::TextButton(TEXT)
{
	setWantsKeyboardFocus(false);
	setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
	setColour(juce::TextButton::textColourOffId, theme::DIM_TEXT.brighter(0.5f));
}

void BusesRow::show(const Project& project)
{
	const auto has_automation = [](const Track& track) { return !automated_parameters(track).empty(); };

	expanded = project.shows_buses;
	hides_automation = !expanded && (has_automation(project.master) || std::ranges::any_of(project.buses, has_automation));
	repaint();
}

void BusesRow::paintButton(juce::Graphics& graphics, bool is_hovered, bool is_down)
{
	juce::TextButton::paintButton(graphics, is_hovered, is_down);

	const juce::Point centre{(float) getWidth() - CHEVRON_MARGIN, (float) getHeight() / 2.0f};
	paint_expander(graphics, centre, expanded, hides_automation ? theme::ACCENT : findColour(juce::TextButton::textColourOffId));
}
