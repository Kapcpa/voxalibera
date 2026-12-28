#pragma once

#include "engine/plugins/builtin/builtin_processor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace effect_layout
{
	inline constexpr int HEADER_HEIGHT = 40;
	inline constexpr int PADDING = 16;
	inline constexpr int KNOB_WIDTH = 88;
	inline constexpr int KNOB_GAP = 8;
	inline constexpr int NAME_HEIGHT = 18;
	inline constexpr int VALUE_HEIGHT = 20;
	inline constexpr int KNOB_HEIGHT = 102;
	inline constexpr int CHOICE_HEIGHT = 26;
}

void style_control_name(juce::Label& label, const juce::String& text);
void style_knob(juce::Slider& slider, const BuiltinParameterInfo& info);
void paint_effect_header(juce::Graphics& graphics, juce::Rectangle<int> area, const juce::String& title);
void paint_effect_panel(juce::Graphics& graphics, juce::Rectangle<int> area);
