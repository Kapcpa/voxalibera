#pragma once

#include "core/project/model.h"

juce::var write_pattern(const Pattern& pattern);
Pattern read_pattern(const juce::var& json);
juce::var write_pattern_clip(const PatternClip& clip);
PatternClip read_pattern_clip(const juce::var& json);
juce::var write_sample(const DrumSample& sample);
DrumSample read_sample(const juce::var& json);
