#include "ui/tracks/automation_lane_header.h"

#include "core/plugins/automatable_parameters.h"
#include "ui/theme.h"

namespace
{
	constexpr int COLOUR_STRIP_WIDTH = 6;
	constexpr int INDENT = 18;
	constexpr int PADDING = 8;
	constexpr int ROW_HEIGHT = 22;
	constexpr int BUTTON_SIZE = 22;
	constexpr int GAP = 3;
	constexpr float VALUE_FONT_SIZE = 12.0f;
	constexpr float STRIP_ALPHA = 0.5f;
	constexpr auto HIDE_TEXT = "\xc3\x97";
}

AutomationLaneHeader::AutomationLaneHeader(AppContext& context, TrackId track, const ParameterAddress& address) : context(context), track(track), address(address)
{
	parameter_button.setTooltip("Choose what this lane automates");
	parameter_button.onClick = [this] {
		choose_parameter(parameter_button, [&automation = this->context.automation, id = this->track, from = this->address](const ParameterAddress& to) { automation.change_lane(id, from, to); });
	};

	add_button.setTooltip("Add another automation lane");
	add_button.onClick = [this] {
		choose_parameter(add_button, [&automation = this->context.automation, id = this->track](const ParameterAddress& chosen) { automation.add_lane(id, chosen); });
	};

	hide_button.setButtonText(juce::CharPointer_UTF8(HIDE_TEXT));
	hide_button.setTooltip("Hide this lane, its automation keeps playing");
	hide_button.onClick = [this] { this->context.automation.hide_lane(this->track, this->address); };

	value.setFont(juce::FontOptions(VALUE_FONT_SIZE));
	value.setColour(juce::Label::textColourId, theme::DIM_TEXT.brighter(0.5f));
	value.setInterceptsMouseClicks(false, false);
	addAndMakeVisible(value);

	for (auto* button : {&parameter_button, &add_button, &hide_button}) {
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

void AutomationLaneHeader::choose_parameter(juce::Component& target, const std::function<void(const ParameterAddress&)>& on_choose)
{
	const auto* owner = context.project.find_track(track);

	if (owner == nullptr)
		return;

	const auto automated = automated_parameters(*owner);
	const auto add_to = [&](juce::PopupMenu& menu, const AutomatableParameter& parameter) {
		menu.addItem(parameter.name, true, std::ranges::find(automated, parameter.address) != automated.end(), [on_choose, chosen = parameter.address] { on_choose(chosen); });
	};

	juce::PopupMenu menu;

	for (const auto& parameter : track_parameters(context.project, *owner))
		add_to(menu, parameter);

	menu.addSeparator();

	for (const auto& effect : effect_parameters(context.plugins, *owner)) {
		juce::PopupMenu parameters;

		for (const auto& parameter : effect.parameters)
			add_to(parameters, parameter);

		menu.addSubMenu(effect.name, parameters);
	}

	menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target));
}

void AutomationLaneHeader::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::PANEL_BACKGROUND);
	graphics.setColour(colour.withAlpha(STRIP_ALPHA));
	graphics.fillRect(getLocalBounds().removeFromLeft(COLOUR_STRIP_WIDTH));
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawHorizontalLine(getHeight() - 1, 0.0f, (float) getWidth());
}

void AutomationLaneHeader::resized()
{
	auto area = getLocalBounds().withTrimmedLeft(INDENT).reduced(PADDING, PADDING);
	auto top = area.removeFromTop(ROW_HEIGHT);

	for (auto* button : {&hide_button, &add_button}) {
		button->setBounds(top.removeFromRight(BUTTON_SIZE));
		top.removeFromRight(GAP);
	}

	parameter_button.setBounds(top);
	area.removeFromTop(GAP);
	value.setBounds(area.removeFromTop(ROW_HEIGHT));
}
