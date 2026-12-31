#pragma once

#include "core/app_context.h"
#include "ui/drum_rack/step_row.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>

class PatternBar : public juce::Component
{
public:
	explicit PatternBar(AppContext& context);

	void show(const Track& rack, PatternId current);
	void resized() override;

	StepMode step_mode() const { return mode; }

	std::function<void(PatternId)> on_show;
	std::function<void()> on_mode_changed;

private:
	void set_up_buttons();
	void set_up_modes();
	void set_up_length();
	void set_up_grid();
	void set_up_swing();
	void show_length(const Pattern* pattern);
	void show_grid(const Pattern* pattern);
	void set_mode(StepMode chosen);
	void show_loop();
	void choose(PatternId id);
	void remove_shown();
	void add_to_track();
	void toggle_loop();
	std::int64_t playhead_tick() const;

	AppContext& context;
	TrackId rack;
	PatternId shown;
	StepMode mode = StepMode::steps;
	std::map<PatternId, std::unique_ptr<juce::TextButton>> buttons;
	std::vector<PatternId> order;
	juce::TextButton add_button{"+"};
	juce::TextButton remove_button{juce::String::fromUTF8("\xe2\x88\x92")};
	juce::TextButton steps_button{"Steps"};
	juce::TextButton velocity_button{"Velocity"};
	juce::TextButton repeat_button{"Repeat"};
	juce::ComboBox length_box;
	juce::ComboBox grid_box;
	juce::Slider swing{juce::Slider::LinearBarVertical, juce::Slider::TextBoxBelow};
	juce::TextButton loop_button{"Loop"};
	juce::TextButton track_button{"Add to Track"};
};
