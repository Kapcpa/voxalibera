#include "ui/drum_rack/pattern_bar.h"

#include "ui/theme.h"

#include <algorithm>

namespace
{
	constexpr int BUTTON_WIDTH = 28;
	constexpr int GAP = 3;
	constexpr int TRACK_BUTTON_WIDTH = 104;
}

PatternBar::PatternBar()
{
	add_button.setWantsKeyboardFocus(false);
	add_button.onClick = [this] {
		if (on_add)
			on_add();
	};
	track_button.setWantsKeyboardFocus(false);
	track_button.onClick = [this] {
		if (on_add_to_track)
			on_add_to_track();
	};
	addAndMakeVisible(add_button);
	addAndMakeVisible(track_button);
}

void PatternBar::show(const Track& rack, PatternId current)
{
	order.clear();
	std::erase_if(buttons, [&](const auto& entry) { return std::ranges::find(rack.patterns, entry.first, &Pattern::id) == rack.patterns.end(); });

	for (const auto& pattern : rack.patterns) {
		auto& button = buttons[pattern.id];
		order.push_back(pattern.id);

		if (button == nullptr) {
			button = std::make_unique<juce::TextButton>();
			button->setWantsKeyboardFocus(false);
			button->setColour(juce::TextButton::textColourOnId, theme::WINDOW_BACKGROUND);
			button->onClick = [this, id = pattern.id] {
				if (on_choose)
					on_choose(id);
			};
			addAndMakeVisible(*button);
		}

		button->setButtonText(pattern.name);
		button->setColour(juce::TextButton::buttonOnColourId, juce::Colour(rack.colour));
		button->setToggleState(pattern.id == current, juce::dontSendNotification);
	}

	track_button.setEnabled(current.is_valid());
	resized();
}

void PatternBar::resized()
{
	auto area = getLocalBounds();
	track_button.setBounds(area.removeFromRight(TRACK_BUTTON_WIDTH));

	for (const auto id : order) {
		buttons[id]->setBounds(area.removeFromLeft(BUTTON_WIDTH));
		area.removeFromLeft(GAP);
	}

	add_button.setBounds(area.removeFromLeft(BUTTON_WIDTH));
}
