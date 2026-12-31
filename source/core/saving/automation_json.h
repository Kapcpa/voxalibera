#pragma once

#include "core/project/model.h"

#include <juce_core/juce_core.h>

void write_curve(juce::DynamicObject& object, const juce::String& key, const AutomationCurve& curve);
AutomationCurve read_curve(const juce::var& json);
void write_lanes(juce::DynamicObject& object, const Track& track);
void read_lanes(const juce::var& json, Track& track);
