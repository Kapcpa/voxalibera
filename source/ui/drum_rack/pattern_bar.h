#pragma once

#include "core/project/model.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>

class PatternButton : public juce::TextButton
{
public:
	explicit PatternButton(PatternId id);

	void mouseDrag(const juce::MouseEvent& event) override;

private:
	PatternId id;
};

class PatternBar : public juce::Component
{
public:
	PatternBar();

	void show(const Track& rack, PatternId current);
	void resized() override;

	std::function<void(PatternId)> on_choose;
	std::function<void()> on_add;

private:
	std::map<PatternId, std::unique_ptr<PatternButton>> buttons;
	std::vector<PatternId> order;
	juce::TextButton add_button{"+"};
};
