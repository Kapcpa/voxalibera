#pragma once

#include "core/audio/midi_devices.h"
#include "core/project/model.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <vector>

TrackInput aligned_input(TrackInput input, TrackChannels channels);
std::vector<TrackInput> input_choices(juce::AudioDeviceManager& devices, TrackChannels channels, TrackInput current);
std::vector<TrackMidiInput> midi_input_choices(const MidiDevices& devices, const TrackMidiInput& current);
