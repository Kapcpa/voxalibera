#include "core/audio/midi_devices.h"

#include "core/log.h"

#include <algorithm>
#include <utility>

namespace
{
	constexpr double ACTIVITY_MILLISECONDS = 120.0;
}

class MidiDevices::Port : private juce::MidiInputCallback
{
public:
	Port(MidiQueue& queue, int source, const juce::MidiDeviceInfo& info) : name(info.name), queue(queue), source(source), input(juce::MidiInput::openDevice(info.identifier, this))
	{
		if (input != nullptr)
			input->start();
	}

	~Port() override
	{
		input.reset();
		queue.release_keys(source, juce::Time::getMillisecondCounterHiRes());
	}

	bool is_open() const { return input != nullptr; }
	bool is_active(double now) const { return now - last_message.load(std::memory_order_relaxed) < ACTIVITY_MILLISECONDS; }

	const juce::String name;

private:
	void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) override
	{
		const auto now = juce::Time::getMillisecondCounterHiRes();

		if (queue.push(source, message, now))
			last_message.store(now, std::memory_order_relaxed);
	}

	MidiQueue& queue;
	const int source;
	std::atomic<double> last_message{-ACTIVITY_MILLISECONDS};
	std::unique_ptr<juce::MidiInput> input;
};

MidiDevices::MidiDevices(MidiQueue& queue, Settings& settings) : queue(queue), settings(settings), connection(juce::MidiDeviceListConnection::make([this] { list_changed = true; }))
{
}

MidiDevices::~MidiDevices() = default;

void MidiDevices::update()
{
	if (std::exchange(list_changed, false))
		refresh();

	log_dropped_events();
}

void MidiDevices::set_enabled(const juce::String& name, bool enabled)
{
	if (enabled)
		settings.disabled_midi_inputs.removeString(name);
	else
		settings.disabled_midi_inputs.addIfNotAlreadyThere(name);

	settings.save();
	refresh();
}

void MidiDevices::refresh()
{
	auto available = juce::MidiInput::getAvailableDevices();

	for (auto& info : available)
		info.name = port_names.name_of(info.identifier, info.name);

	const auto is_enabled = [this](const juce::String& name) { return !settings.disabled_midi_inputs.contains(name); };

	std::erase_if(ports, [&](const auto& entry) {
		const auto connected = std::ranges::any_of(available, [&](const auto& info) { return info.identifier == entry.first && info.name == entry.second->name; });

		if (!connected)
			log_event("MIDI input disconnected: " + entry.second->name);

		return !connected || !is_enabled(entry.second->name) || !entry.second->is_open();
	});

	devices.clear();

	for (const auto& info : available) {
		const auto enabled = is_enabled(info.name);

		if (enabled && !ports.contains(info.identifier)) {
			const auto& port = ports[info.identifier] = std::make_unique<Port>(queue, source_named(info.name), info);
			log_event((port->is_open() ? "MIDI input opened: " : "Could not open MIDI input: ") + info.name);
		}

		const auto open = enabled && ports.at(info.identifier)->is_open();
		const auto listed = std::ranges::find(devices, info.name, &MidiDevice::name);

		if (listed == devices.end())
			devices.push_back({info.name, enabled, open});
		else
			listed->open = listed->open || open;
	}

	++changes;
}

int MidiDevices::source_named(const juce::String& name)
{
	return sources.try_emplace(name, (int) sources.size() + ALL_MIDI_SOURCES + 1).first->second;
}

int MidiDevices::source_for(const TrackMidiInput& input)
{
	switch (input.kind) {
		case TrackMidiInput::Kind::all:
			return ALL_MIDI_SOURCES;
		case TrackMidiInput::Kind::device:
			return source_named(input.device);
		case TrackMidiInput::Kind::none:
			break;
	}

	return NO_MIDI_SOURCE;
}

bool MidiDevices::is_active(const TrackMidiInput& input) const
{
	const auto now = juce::Time::getMillisecondCounterHiRes();
	return std::ranges::any_of(ports, [&](const auto& entry) { return input.hears(entry.second->name) && entry.second->is_active(now); });
}

void MidiDevices::log_dropped_events()
{
	const auto dropped = queue.dropped.load();

	if (dropped == logged_drops)
		return;

	log_event("Dropped " + juce::String(dropped - logged_drops) + " MIDI events: too many at once");
	logged_drops = dropped;
}
