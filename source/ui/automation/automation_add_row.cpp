#include "ui/automation/automation_add_row.h"

#include "ui/automation/automation_lane_header.h"
#include "ui/automation/automation_menu.h"
#include "ui/theme.h"

namespace
{
	constexpr int VERTICAL_MARGIN = 4;
}

AutomationAddRow::AutomationAddRow(AppContext& context, TrackId track)
{
	add_button.setWantsKeyboardFocus(false);
	add_button.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
	add_button.setColour(juce::TextButton::textColourOffId, theme::DIM_TEXT.brighter(0.5f));
	add_button.onClick = [this, &context, track] {
		show_automation_menu(context, track, add_button, [&automation = context.automation, track](const ParameterAddress& chosen) { automation.add_lane(track, chosen); });
	};
	addAndMakeVisible(add_button);
}

void AutomationAddRow::show(juce::Colour track_colour)
{
	colour = track_colour;
	repaint();
}

void AutomationAddRow::paint(juce::Graphics& graphics)
{
	AutomationLaneHeader::paint_background(graphics, getLocalBounds(), colour);
}

void AutomationAddRow::resized()
{
	add_button.setBounds(getLocalBounds().withTrimmedLeft(AutomationLaneHeader::INDENT).reduced(AutomationLaneHeader::PADDING, VERTICAL_MARGIN));
}
