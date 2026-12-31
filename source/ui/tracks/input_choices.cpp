#include "ui/tracks/input_choices.h"

#include <algorithm>

namespace
{
	constexpr int FALLBACK_INPUT_COUNT = 2;

	int device_input_count(juce::AudioDeviceManager& devices)
	{
		auto* device = devices.getCurrentAudioDevice();
		return device != nullptr ? device->getInputChannelNames().size() : FALLBACK_INPUT_COUNT;
	}
}

TrackInput aligned_input(TrackInput input, TrackChannels channels)
{
	if (!input.is_connected())
		return input;

	return {input.first_channel - input.first_channel % channel_count(channels)};
}

std::vector<TrackInput> input_choices(juce::AudioDeviceManager& devices, TrackChannels channels, TrackInput current)
{
	const auto count = device_input_count(devices);
	const auto step = channel_count(channels);
	std::vector<TrackInput> choices;

	for (int first = 0; first + step <= count; first += step)
		choices.push_back({first});

	if (current.is_connected() && std::ranges::find(choices, current) == choices.end())
		choices.push_back(current);

	choices.push_back({TrackInput::NONE});
	return choices;
}

std::vector<TrackMidiInput> midi_input_choices(const MidiDevices& devices, const TrackMidiInput& current)
{
	std::vector<TrackMidiInput> choices{{TrackMidiInput::Kind::all, {}}};

	for (const auto& device : devices.connected())
		if (device.enabled)
			choices.push_back({TrackMidiInput::Kind::device, device.name});

	if (current.kind == TrackMidiInput::Kind::device && std::ranges::find(choices, current) == choices.end())
		choices.push_back(current);

	choices.push_back({TrackMidiInput::Kind::none, {}});
	return choices;
}
