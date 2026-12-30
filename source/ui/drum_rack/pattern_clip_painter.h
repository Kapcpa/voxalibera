#pragma once

#include "core/project/model.h"

#include <juce_gui_basics/juce_gui_basics.h>

void paint_pattern_clip(juce::Graphics& graphics, juce::Rectangle<float> bounds, const Track& rack, const PatternClip& clip, bool selected);
