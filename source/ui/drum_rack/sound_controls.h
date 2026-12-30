#pragma once

#include "core/app_context.h"
#include "ui/drum_rack/knob.h"

#include <juce_gui_basics/juce_gui_basics.h>

class SoundControls : public juce::Component
{
public:
	static constexpr int WIDTH = 220;

	explicit SoundControls(AppContext& context);

	void show(const Track* sound);
	void paint(juce::Graphics& graphics) override;
	void resized() override;

private:
	AppContext& context;
	TrackId shown;
	juce::Label title;
	NamedKnob tune{"Tune"};
	NamedKnob decay{"Decay"};
	juce::Label choke_name;
	juce::ComboBox choke;
	juce::Label choke_hint;
};
