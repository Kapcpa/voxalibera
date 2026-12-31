#pragma once

#include "core/project/model.h"

juce::var write_midi_clip(const MidiClip& clip);
MidiClip read_midi_clip(const juce::var& json);
