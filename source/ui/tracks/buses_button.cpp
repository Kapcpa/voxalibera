#include "ui/tracks/buses_button.h"

#include "core/project/automation.h"
#include "ui/theme.h"

#include <algorithm>

namespace
{
	constexpr auto TEXT = "Buses";
	constexpr float DOT_SIZE = 5.0f;
	constexpr float DOT_MARGIN = 4.0f;
}

BusesButton::BusesButton() : juce::TextButton(TEXT)
{
	setTooltip("Show the buses and the master below the tracks");
	setColour(juce::TextButton::buttonOnColourId, theme::ACCENT);
	setWantsKeyboardFocus(false);
}

void BusesButton::show(const Project& project)
{
	const auto has_automation = [](const Track& track) { return !automated_parameters(track).empty(); };

	hides_automation = !project.shows_buses && (has_automation(project.master) || std::ranges::any_of(project.buses, has_automation));
	setToggleState(project.shows_buses, juce::dontSendNotification);
	repaint();
}

void BusesButton::paintButton(juce::Graphics& graphics, bool is_hovered, bool is_down)
{
	juce::TextButton::paintButton(graphics, is_hovered, is_down);

	if (!hides_automation)
		return;

	graphics.setColour(theme::ACCENT);
	graphics.fillEllipse((float) getWidth() - DOT_MARGIN - DOT_SIZE, DOT_MARGIN, DOT_SIZE, DOT_SIZE);
}
