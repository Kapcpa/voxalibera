#include "core/saving/track_json.h"

#include "core/saving/automation_json.h"
#include "core/saving/drum_rack_json.h"
#include "core/saving/midi_clip_json.h"
#include "core/saving/project_json.h"

#include <algorithm>

using namespace project_json;

namespace
{
	constexpr auto MONO = "mono";
	constexpr auto STEREO = "stereo";
	constexpr auto AUDIO = "audio";
	constexpr auto DRUM_RACK = "drum-rack";
	constexpr auto INSTRUMENT = "instrument";
	constexpr auto ALL_MIDI_INPUTS = "all";

	const char* kind_name(TrackKind kind)
	{
		switch (kind) {
			case TrackKind::audio:
				return AUDIO;
			case TrackKind::drum_rack:
				return DRUM_RACK;
			case TrackKind::instrument:
				return INSTRUMENT;
		}

		return AUDIO;
	}

	juce::String colour_text(std::uint32_t argb)
	{
		return "#" + juce::String::toHexString((int) (argb & 0xffffff)).paddedLeft('0', 6);
	}

	std::uint32_t colour_from(const juce::String& text)
	{
		return 0xff000000 | (std::uint32_t) text.fromFirstOccurrenceOf("#", false, false).getHexValue32();
	}

	juce::var write_clip(const Clip& clip)
	{
		Object object = new juce::DynamicObject();
		object->setProperty("id", clip.id.value);
		object->setProperty("file", clip.file);
		object->setProperty("start", (juce::int64) clip.start);
		object->setProperty("source-offset", (juce::int64) clip.source_offset);
		object->setProperty("length", (juce::int64) clip.length);
		object->setProperty("source-length", (juce::int64) clip.source_length);
		object->setProperty("gain-db", clip.gain_db);
		object->setProperty("lane", clip.lane);
		object->setProperty("active", clip.active);
		object->setProperty("fade-in", (juce::int64) clip.fade_in);
		object->setProperty("fade-out", (juce::int64) clip.fade_out);
		return object.get();
	}

	Clip read_clip(const juce::var& json)
	{
		Clip clip;
		clip.id = ClipId{(int) read(json, "id", 0)};
		clip.file = read(json, "file", "").toString();
		clip.start = read_samples(json, "start");
		clip.source_offset = read_samples(json, "source-offset");
		clip.length = read_samples(json, "length");
		clip.source_length = std::max(read_samples(json, "source-length"), clip.source_offset + clip.length);
		clip.gain_db = (float) read(json, "gain-db", 0.0);
		clip.lane = (int) read(json, "lane", 0);
		clip.active = (bool) read(json, "active", true);
		clip.fade_in = read_samples(json, "fade-in");
		clip.fade_out = read_samples(json, "fade-out");
		return clip;
	}

	juce::var write_plugin(const Plugin& plugin)
	{
		Object object = new juce::DynamicObject();
		object->setProperty("id", plugin.id.value);
		object->setProperty("format", plugin.format);
		object->setProperty("identifier", plugin.identifier);
		object->setProperty("name", plugin.name);
		object->setProperty("manufacturer", plugin.manufacturer);
		object->setProperty("version", plugin.version);
		object->setProperty("bypass", plugin.bypass);

		if (!plugin.state.isEmpty())
			object->setProperty("state", plugin.state.toBase64Encoding());

		if (!plugin.automation.empty()) {
			Object automation = new juce::DynamicObject();

			for (const auto& [parameter, curve] : plugin.automation)
				write_curve(*automation, parameter, curve);

			object->setProperty("automation", automation.get());
		}

		return object.get();
	}

	Plugin read_plugin(const juce::var& json)
	{
		Plugin plugin;
		plugin.id = PluginId{(int) read(json, "id", 0)};
		plugin.format = read(json, "format", "").toString();
		plugin.identifier = read(json, "identifier", "").toString();
		plugin.name = read(json, "name", "").toString();
		plugin.manufacturer = read(json, "manufacturer", "").toString();
		plugin.version = read(json, "version", "").toString();
		plugin.bypass = (bool) read(json, "bypass", false);
		plugin.state.fromBase64Encoding(read(json, "state", "").toString());

		if (const auto* automation = read(json, "automation", juce::var()).getDynamicObject())
			for (const auto& [parameter, points] : automation->getProperties())
				if (auto curve = read_curve(points); !curve.is_empty())
					plugin.automation[parameter.toString()] = std::move(curve);

		return plugin;
	}

	juce::var write_send(const Send& send)
	{
		Object object = new juce::DynamicObject();
		object->setProperty("bus", send.bus.value);
		object->setProperty("level-db", send.level_db);
		object->setProperty("pre-fader", send.pre_fader);
		write_curve(*object, "level-automation", send.automation);
		return object.get();
	}

	Send read_send(const juce::var& json)
	{
		Send send;
		send.bus = TrackId{(int) read(json, "bus", 0)};
		send.level_db = (float) read(json, "level-db", 0.0);
		send.pre_fader = (bool) read(json, "pre-fader", false);
		send.automation = read_curve(read(json, "level-automation", juce::var()));
		return send;
	}

	juce::var write_sound(const Track& sound)
	{
		auto json = write_track(sound);
		json.getDynamicObject()->setProperty("sample", write_sample(sound.sample));
		return json;
	}

	Track read_plain_track(const juce::var& json)
	{
		const auto output = read(json, "output", juce::var());
		const auto input = read(json, "input", juce::var());

		Track track;
		track.id = TrackId{(int) read(json, "id", 0)};
		track.name = read(json, "name", "").toString();
		track.colour = colour_from(read(json, "colour", "#808080").toString());
		track.channels = read(json, "channels", MONO).toString() == STEREO ? TrackChannels::stereo : TrackChannels::mono;
		track.input = TrackInput{input.isVoid() ? TrackInput::NONE : (int) input};
		track.armed = (bool) read(json, "armed", false);
		track.mute = (bool) read(json, "mute", false);
		track.solo = (bool) read(json, "solo", false);
		track.plugins_bypassed = (bool) read(json, "plugins-bypassed", false);
		track.volume_db = (float) read(json, "volume-db", 0.0);
		track.pan = (float) read(json, "pan", 0.0);
		track.volume_automation = read_curve(read(json, "volume-automation", juce::var()));
		track.pan_automation = read_curve(read(json, "pan-automation", juce::var()));

		read_lanes(json, track);
		track.output = output.isVoid() ? MASTER_TRACK : TrackId{(int) output};

		if (const auto* sends = read(json, "sends", juce::var()).getArray())
			for (const auto& send : *sends)
				track.sends.push_back(read_send(send));

		if (const auto* clips = read(json, "clips", juce::var()).getArray())
			for (const auto& clip : *clips)
				track.clips.push_back(read_clip(clip));

		if (const auto* plugins = read(json, "plugins", juce::var()).getArray())
			for (const auto& plugin : *plugins)
				track.plugins.push_back(read_plugin(plugin));

		return track;
	}

	Track read_sound(const juce::var& json)
	{
		auto sound = read_bus(json);
		sound.sample = read_sample(read(json, "sample", juce::var()));
		return sound;
	}

	juce::var write_midi_input(const TrackMidiInput& input)
	{
		if (input.kind == TrackMidiInput::Kind::all)
			return ALL_MIDI_INPUTS;

		if (input.kind == TrackMidiInput::Kind::none)
			return {};

		Object object = new juce::DynamicObject();
		object->setProperty("device", input.device);
		return object.get();
	}

	TrackMidiInput read_midi_input(const juce::var& json)
	{
		if (json.isObject())
			return {TrackMidiInput::Kind::device, read(json, "device", "").toString()};

		return {json.isVoid() ? TrackMidiInput::Kind::none : TrackMidiInput::Kind::all, {}};
	}

	Track read_instrument_track(const juce::var& json)
	{
		auto track = read_bus(json);
		track.kind = TrackKind::instrument;
		track.midi_input = read_midi_input(read(json, "midi-input", ALL_MIDI_INPUTS));
		track.midi_clips = read_list(json, "midi-clips", read_midi_clip);
		track.bend_range = std::clamp((int) read(json, "bend-range", Track::DEFAULT_BEND_RANGE), 1, Track::MAX_BEND_RANGE);

		if (const auto instrument = read(json, "instrument", juce::var()); instrument.isObject())
			track.instrument = read_plugin(instrument);

		return track;
	}
}

juce::var write_track(const Track& track)
{
	juce::Array<juce::var> sends;

	for (const auto& send : track.sends)
		sends.add(write_send(send));

	juce::Array<juce::var> clips;

	for (const auto& clip : track.clips)
		clips.add(write_clip(clip));

	juce::Array<juce::var> plugins;

	for (const auto& plugin : track.plugins)
		plugins.add(write_plugin(plugin));

	Object object = new juce::DynamicObject();
	object->setProperty("id", track.id.value);
	object->setProperty("kind", kind_name(track.kind));
	object->setProperty("name", track.name);
	object->setProperty("colour", colour_text(track.colour));
	object->setProperty("channels", track.channels == TrackChannels::stereo ? STEREO : MONO);
	object->setProperty("input", track.input.is_connected() ? juce::var(track.input.first_channel) : juce::var());
	object->setProperty("armed", track.armed);
	object->setProperty("mute", track.mute);
	object->setProperty("solo", track.solo);
	object->setProperty("plugins-bypassed", track.plugins_bypassed);
	object->setProperty("volume-db", track.volume_db);
	object->setProperty("pan", track.pan);
	write_curve(*object, "volume-automation", track.volume_automation);
	write_curve(*object, "pan-automation", track.pan_automation);

	write_lanes(*object, track);
	object->setProperty("output", track.output == MASTER_TRACK ? juce::var() : juce::var(track.output.value));
	object->setProperty("sends", sends);
	object->setProperty("clips", clips);
	object->setProperty("plugins", plugins);

	if (track.kind == TrackKind::instrument) {
		object->setProperty("midi-input", write_midi_input(track.midi_input));
		object->setProperty("bend-range", track.bend_range);
		object->setProperty("midi-clips", write_list(track.midi_clips, write_midi_clip));
	}

	if (track.instrument)
		object->setProperty("instrument", write_plugin(*track.instrument));

	if (track.kind == TrackKind::drum_rack) {
		object->setProperty("shows-sounds", track.shows_sounds);
		object->setProperty("sounds", write_list(track.sounds, write_sound));
		object->setProperty("patterns", write_list(track.patterns, write_pattern));
		object->setProperty("pattern-clips", write_list(track.pattern_clips, write_pattern_clip));
	}

	return object.get();
}

Track read_track(const juce::var& json)
{
	const auto kind = read(json, "kind", AUDIO).toString();

	if (kind == INSTRUMENT)
		return read_instrument_track(json);

	if (kind != DRUM_RACK)
		return read_plain_track(json);

	auto rack = read_bus(json);
	rack.kind = TrackKind::drum_rack;
	rack.shows_sounds = (bool) read(json, "shows-sounds", true);
	rack.sounds = read_list(json, "sounds", read_sound);
	rack.patterns = read_list(json, "patterns", read_pattern);
	rack.pattern_clips = read_list(json, "pattern-clips", read_pattern_clip);
	return rack;
}

Track read_bus(const juce::var& json)
{
	auto bus = read_plain_track(json);
	bus.channels = TrackChannels::stereo;
	bus.input = {TrackInput::NONE};
	bus.armed = false;
	bus.clips.clear();
	return bus;
}

juce::var write_master(const Track& master)
{
	juce::Array<juce::var> plugins;

	for (const auto& plugin : master.plugins)
		plugins.add(write_plugin(plugin));

	Object object = new juce::DynamicObject();
	object->setProperty("plugins-bypassed", master.plugins_bypassed);
	write_curve(*object, "volume-automation", master.volume_automation);
	write_lanes(*object, master);
	object->setProperty("plugins", plugins);
	return object.get();
}

Track read_master(const juce::var& json)
{
	auto master = master_track();
	master.plugins_bypassed = (bool) read(json, "plugins-bypassed", false);
	master.volume_automation = read_curve(read(json, "volume-automation", juce::var()));
	read_lanes(json, master);

	if (const auto* plugins = read(json, "plugins", juce::var()).getArray())
		for (const auto& plugin : *plugins)
			master.plugins.push_back(read_plugin(plugin));

	return master;
}
