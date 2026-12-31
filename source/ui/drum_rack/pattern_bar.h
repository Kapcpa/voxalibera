#pragma once

#include "core/project/model.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>

class PatternBar : public juce::Component
{
public:
	PatternBar();

	void show(const Track& rack, PatternId current);
	void resized() override;

	std::function<void(PatternId)> on_choose;
	std::function<void()> on_add;
	std::function<void()> on_add_to_track;

private:
	std::map<PatternId, std::unique_ptr<juce::TextButton>> buttons;
	std::vector<PatternId> order;
	juce::TextButton add_button{"+"};
	juce::TextButton track_button{"Add to Track"};
};
