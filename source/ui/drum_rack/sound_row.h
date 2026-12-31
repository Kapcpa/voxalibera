#pragma once

#include "core/app_context.h"
#include "ui/drum_rack/step_row.h"

#include <juce_gui_basics/juce_gui_basics.h>

class SoundRow : public juce::Component
{
public:
	static constexpr int HEIGHT = 26;
	static constexpr int NAME_WIDTH = 200;

	SoundRow(AppContext& context, TrackId id);

	void show(const Track& sound, const Pattern* pattern, bool edits_repeats, bool selected);
	void show_playing(std::optional<std::int64_t> position) { steps.show_playing(position); }
	void show_drop_target(bool is_target);

	void paint(juce::Graphics& graphics) override;
	void resized() override;
	void mouseDown(const juce::MouseEvent& event) override;

private:
	void style_toggle(juce::TextButton& button, juce::Colour on_colour);

	AppContext& context;
	TrackId id;
	juce::Colour colour;
	bool selected = false;
	bool drop_target = false;
	juce::Label name;
	juce::TextButton mute_button{"M"};
	juce::TextButton solo_button{"S"};
	StepRow steps;
};
