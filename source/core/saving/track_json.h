#pragma once

#include "core/project/model.h"

#include <juce_core/juce_core.h>

juce::var write_track(const Track& track);
Track read_track(const juce::var& json);
Track read_bus(const juce::var& json);
juce::var write_master(const Track& master);
Track read_master(const juce::var& json);
