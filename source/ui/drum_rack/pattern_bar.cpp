#include "ui/drum_rack/pattern_bar.h"

#include "ui/theme.h"

#include <algorithm>

namespace
{
	constexpr int BUTTON_WIDTH = 28;
	constexpr int GAP = 3;
	constexpr int DRAG_THRESHOLD = 5;
}

PatternButton::PatternButton(PatternId id) : id(id)
{
	setWantsKeyboardFocus(false);
	setColour(juce::TextButton::textColourOnId, theme::WINDOW_BACKGROUND);
}

void PatternButton::mouseDrag(const juce::MouseEvent& event)
{
	juce::TextButton::mouseDrag(event);

	auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this);

	if (container != nullptr && !container->isDragAndDropActive() && event.getDistanceFromDragStart() >= DRAG_THRESHOLD)
		container->startDragging(id.value, this);
}

PatternBar::PatternBar()
{
	add_button.setWantsKeyboardFocus(false);
	add_button.onClick = [this] {
		if (on_add)
			on_add();
	};
	addAndMakeVisible(add_button);
}

void PatternBar::show(const Track& rack, PatternId current)
{
	order.clear();
	std::erase_if(buttons, [&](const auto& entry) { return std::ranges::find(rack.patterns, entry.first, &Pattern::id) == rack.patterns.end(); });

	for (const auto& pattern : rack.patterns) {
		auto& button = buttons[pattern.id];
		order.push_back(pattern.id);

		if (button == nullptr) {
			button = std::make_unique<PatternButton>(pattern.id);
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

	resized();
}

void PatternBar::resized()
{
	auto area = getLocalBounds();

	for (const auto id : order) {
		buttons[id]->setBounds(area.removeFromLeft(BUTTON_WIDTH));
		area.removeFromLeft(GAP);
	}

	add_button.setBounds(area.removeFromLeft(BUTTON_WIDTH));
}
