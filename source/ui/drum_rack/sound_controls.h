#pragma once

#include "core/app_context.h"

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
	struct Knob
	{
		juce::Slider slider{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow};
		juce::Label name;
	};

	void set_up(Knob& knob, const juce::String& text, double lowest, double highest, double step, double default_value);

	AppContext& context;
	TrackId shown;
	juce::Label title;
	Knob tune;
	Knob decay;
	juce::Label choke_name;
	juce::ComboBox choke;
	juce::Label choke_hint;
};
