#include "ui/automation/automation_lane_header.h"

#include "core/automation/automatable_parameters.h"
#include "ui/automation/automation_menu.h"
#include "ui/theme.h"

namespace
{
	constexpr int COLOUR_STRIP_WIDTH = 6;
	constexpr int ROW_HEIGHT = 22;
	constexpr int BUTTON_SIZE = 22;
	constexpr int GAP = 3;
	constexpr float VALUE_FONT_SIZE = 12.0f;
	constexpr float STRIP_ALPHA = 0.5f;
	constexpr auto REMOVE_TEXT = "\xc3\x97";
}

AutomationLaneHeader::AutomationLaneHeader(AppContext& context, TrackId track, const ParameterAddress& address) : context(context), track(track), address(address)
{
	parameter_button.setTooltip("Choose what to automate here");
	parameter_button.onClick = [this] {
		show_automation_menu(this->context, this->track, parameter_button, [&automation = this->context.automation, id = this->track, from = this->address](const ParameterAddress& to) { automation.change_lane(id, from, to); });
	};

	remove_button.setButtonText(juce::CharPointer_UTF8(REMOVE_TEXT));
	remove_button.setTooltip("Delete this automation");
	remove_button.onClick = [this] { this->context.automation.remove_lane(this->track, this->address); };

	value.setFont(juce::FontOptions(VALUE_FONT_SIZE));
	value.setColour(juce::Label::textColourId, theme::DIM_TEXT.brighter(0.5f));
	value.setInterceptsMouseClicks(false, false);
	addAndMakeVisible(value);

	for (auto* button : {&parameter_button, &remove_button}) {
		button->setWantsKeyboardFocus(false);
		addAndMakeVisible(button);
	}
}

void AutomationLaneHeader::show(juce::Colour track_colour)
{
	colour = track_colour;
	parameter_button.setButtonText(parameter_name(context.project, context.plugins, address));
	repaint();
}

void AutomationLaneHeader::show_value()
{
	value.setText(describe_position(context.plugins, address, context.position_now(address)), juce::dontSendNotification);
}

void AutomationLaneHeader::paint_background(juce::Graphics& graphics, juce::Rectangle<int> bounds, juce::Colour track_colour)
{
	graphics.setColour(theme::PANEL_BACKGROUND);
	graphics.fillRect(bounds);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.fillRect(bounds.removeFromBottom(1));
	graphics.setColour(track_colour.withAlpha(STRIP_ALPHA));
	graphics.fillRect(bounds.removeFromLeft(COLOUR_STRIP_WIDTH));
}

void AutomationLaneHeader::paint(juce::Graphics& graphics)
{
	paint_background(graphics, getLocalBounds(), colour);
}

void AutomationLaneHeader::resized()
{
	auto area = getLocalBounds().withTrimmedLeft(INDENT).reduced(PADDING, PADDING);
	auto top = area.removeFromTop(ROW_HEIGHT);

	remove_button.setBounds(top.removeFromRight(BUTTON_SIZE));
	top.removeFromRight(GAP);
	parameter_button.setBounds(top);
	area.removeFromTop(GAP);
	value.setBounds(area.removeFromTop(ROW_HEIGHT));
}
