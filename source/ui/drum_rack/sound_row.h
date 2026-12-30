#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

class SoundRow : public juce::Component
{
public:
	static constexpr int HEIGHT = 28;
	static constexpr int NAME_WIDTH = 200;

	SoundRow(AppContext& context, TrackId id);

	void show(const Track& sound, bool selected);
	void show_drop_target(bool is_target);

	void paint(juce::Graphics& graphics) override;
	void resized() override;
	void mouseDown(const juce::MouseEvent& event) override;

	std::function<void(TrackId)> on_replace;

private:
	void show_menu();
	void style_toggle(juce::TextButton& button, juce::Colour on_colour);

	AppContext& context;
	TrackId id;
	juce::Colour colour;
	juce::String file_name;
	bool selected = false;
	bool drop_target = false;
	juce::Label name;
	juce::TextButton mute_button{"M"};
	juce::TextButton solo_button{"S"};
};
