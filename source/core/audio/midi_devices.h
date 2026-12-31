#pragma once

#include "core/project/model.h"
#include "core/settings.h"
#include "engine/playback/midi_queue.h"
#include "platform/alsa_midi.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <map>
#include <memory>
#include <vector>

struct MidiDevice
{
	juce::String name;
	bool enabled = true;
	bool open = false;
};

class MidiDevices
{
public:
	MidiDevices(MidiQueue& queue, Settings& settings);
	~MidiDevices();

	void update();
	void set_enabled(const juce::String& name, bool enabled);
	const std::vector<MidiDevice>& connected() const { return devices; }
	int source_for(const TrackMidiInput& input);
	bool is_active(const TrackMidiInput& input) const;
	int revision() const { return changes; }

private:
	class Port;

	void refresh();
	int source_named(const juce::String& name);
	void log_dropped_events();

	MidiQueue& queue;
	Settings& settings;
	MidiPortNames port_names;
	std::map<juce::String, int> sources;
	std::map<juce::String, std::unique_ptr<Port>> ports;
	std::vector<MidiDevice> devices;
	juce::MidiDeviceListConnection connection;
	bool list_changed = true;
	int logged_drops = 0;
	int changes = 0;
};
