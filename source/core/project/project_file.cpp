#include "core/project/project_file.h"

#include "core/project/drum_rack_json.h"
#include "core/project/project_json.h"
#include "core/project/routing.h"

#include <algorithm>
#include <array>
#include <optional>
#include <set>

namespace
{
	using namespace project_json;

	constexpr auto MONO = "mono";
	constexpr auto STEREO = "stereo";
	constexpr auto AUDIO = "audio";
	constexpr auto DRUM_RACK = "drum-rack";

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

	juce::var write_curve(const AutomationCurve& curve)
	{
		juce::Array<juce::var> points;

		for (const auto& point : curve.points) {
			Object object = new juce::DynamicObject();
			object->setProperty("position", (juce::int64) point.position);
			object->setProperty("value", point.value);
			object->setProperty("bend", point.bend);
			points.add(object.get());
		}

		return points;
	}

	void write_curve(juce::DynamicObject& object, const juce::String& key, const AutomationCurve& curve)
	{
		if (!curve.is_empty())
			object.setProperty(key, write_curve(curve));
	}

	constexpr std::array<const char*, 4> PARAMETER_KINDS{"volume", "pan", "send", "effect"};

	juce::var write_lane(const ParameterAddress& address)
	{
		Object object = new juce::DynamicObject();
		object->setProperty("kind", PARAMETER_KINDS[(size_t) address.kind]);

		if (address.kind == ParameterAddress::Kind::send)
			object->setProperty("bus", address.bus.value);

		if (address.kind == ParameterAddress::Kind::effect) {
			object->setProperty("plugin", address.plugin.value);
			object->setProperty("parameter", address.parameter);
		}

		return object.get();
	}

	std::optional<ParameterAddress> read_lane(const juce::var& json, TrackId track)
	{
		const auto kind = std::ranges::find_if(PARAMETER_KINDS, [name = read(json, "kind", "").toString()](const char* known) { return name == known; });

		if (kind == PARAMETER_KINDS.end())
			return std::nullopt;

		switch ((ParameterAddress::Kind) (kind - PARAMETER_KINDS.begin())) {
			case ParameterAddress::Kind::volume:
				return ParameterAddress::volume_of(track);
			case ParameterAddress::Kind::pan:
				return ParameterAddress::pan_of(track);
			case ParameterAddress::Kind::send:
				return ParameterAddress::send_of(track, TrackId{(int) read(json, "bus", 0)});
			case ParameterAddress::Kind::effect:
				break;
		}

		return ParameterAddress::effect_of(PluginId{(int) read(json, "plugin", 0)}, read(json, "parameter", "").toString());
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

	juce::var write_send(const Send& send)
	{
		Object object = new juce::DynamicObject();
		object->setProperty("bus", send.bus.value);
		object->setProperty("level-db", send.level_db);
		object->setProperty("pre-fader", send.pre_fader);
		write_curve(*object, "level-automation", send.automation);
		return object.get();
	}

	void write_lanes(juce::DynamicObject& object, const Track& track)
	{
		object.setProperty("expanded", track.expanded);

		if (track.automation_lanes.empty())
			return;

		juce::Array<juce::var> lanes;

		for (const auto& address : track.automation_lanes)
			lanes.add(write_lane(address));

		object.setProperty("automation-lanes", lanes);
	}

	void read_lanes(const juce::var& json, Track& track)
	{
		track.expanded = (bool) read(json, "expanded", false);

		if (const auto* lanes = read(json, "automation-lanes", juce::var()).getArray())
			for (const auto& lane : *lanes)
				if (const auto address = read_lane(lane, track.id); address && std::ranges::find(track.automation_lanes, *address) == track.automation_lanes.end())
					track.automation_lanes.push_back(*address);
	}

	juce::var write_track(const Track& track);

	juce::var write_sound(const Track& sound)
	{
		auto json = write_track(sound);
		json.getDynamicObject()->setProperty("sample", write_sample(sound.sample));
		return json;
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
		object->setProperty("kind", track.kind == TrackKind::drum_rack ? DRUM_RACK : AUDIO);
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

		if (track.kind == TrackKind::drum_rack) {
			object->setProperty("shows-sounds", track.shows_sounds);
			object->setProperty("sounds", write_list(track.sounds, write_sound));
			object->setProperty("patterns", write_list(track.patterns, write_pattern));
			object->setProperty("pattern-clips", write_list(track.pattern_clips, write_pattern_clip));
		}

		return object.get();
	}

	AutomationCurve read_curve(const juce::var& json)
	{
		AutomationCurve curve;

		if (const auto* points = json.getArray())
			for (const auto& point : *points)
				curve.points.push_back({std::max<std::int64_t>(0, read_samples(point, "position")), (float) read(point, "value", 0.0), std::clamp((float) read(point, "bend", 0.0), -1.0f, 1.0f)});

		std::ranges::stable_sort(curve.points, {}, &AutomationPoint::position);
		return curve;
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

	Send read_send(const juce::var& json)
	{
		Send send;
		send.bus = TrackId{(int) read(json, "bus", 0)};
		send.level_db = (float) read(json, "level-db", 0.0);
		send.pre_fader = (bool) read(json, "pre-fader", false);
		send.automation = read_curve(read(json, "level-automation", juce::var()));
		return send;
	}

	Track read_track(const juce::var& json)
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

	Track read_bus(const juce::var& json)
	{
		auto bus = read_track(json);
		bus.channels = TrackChannels::stereo;
		bus.input = {TrackInput::NONE};
		bus.armed = false;
		bus.clips.clear();
		return bus;
	}

	Track read_sound(const juce::var& json)
	{
		auto sound = read_bus(json);
		sound.sample = read_sample(read(json, "sample", juce::var()));
		return sound;
	}

	Track read_main_track(const juce::var& json)
	{
		if (read(json, "kind", AUDIO).toString() != DRUM_RACK)
			return read_track(json);

		auto rack = read_bus(json);
		rack.kind = TrackKind::drum_rack;
		rack.shows_sounds = (bool) read(json, "shows-sounds", true);
		rack.sounds = read_list(json, "sounds", read_sound);
		rack.patterns = read_list(json, "patterns", read_pattern);
		rack.pattern_clips = read_list(json, "pattern-clips", read_pattern_clip);
		return rack;
	}

	bool is_usable(const Clip& clip)
	{
		return clip.id.is_valid() && clip.file.isNotEmpty() && clip.length > 0 && clip.start >= 0 && clip.source_offset >= 0;
	}

	bool is_usable(const Plugin& plugin)
	{
		return plugin.id.is_valid() && plugin.format.isNotEmpty() && plugin.identifier.isNotEmpty();
	}

	void keep_valid_parts(Project& project, juce::StringArray& problems)
	{
		std::set<int> ids;

		const auto claim = [&](int id) { return id > 0 && ids.insert(id).second; };

		const auto has_bad_id = [&](const Track& track) {
			if (claim(track.id.value))
				return false;

			problems.add("Skipped a track with a missing or repeated id (" + juce::String(track.id.value) + ")");
			return true;
		};

		std::erase_if(project.tracks, has_bad_id);
		std::erase_if(project.buses, has_bad_id);

		for (auto& track : project.tracks) {
			std::erase_if(track.sounds, has_bad_id);

			for (auto& sound : track.sounds)
				sound.output = track.id;

			std::erase_if(track.patterns, [&](const Pattern& pattern) {
				if (pattern.length > 0 && claim(pattern.id.value))
					return false;

				problems.add("Skipped a broken pattern on track \"" + track.name + "\"");
				return true;
			});

			std::erase_if(track.pattern_clips, [&](const PatternClip& clip) {
				const auto has_pattern = std::ranges::find(track.patterns, clip.pattern, &Pattern::id) != track.patterns.end();

				if (has_pattern && clip.start >= 0 && clip.offset >= 0 && clip.length > 0 && claim(clip.id.value))
					return false;

				problems.add("Skipped a broken pattern clip on track \"" + track.name + "\"");
				return true;
			});
		}

		for (auto* owner : project.chain_owners()) {
			auto& track = *owner;

			std::erase_if(track.clips, [&](const Clip& clip) {
				if (is_usable(clip) && claim(clip.id.value))
					return false;

				problems.add("Skipped a broken clip on track \"" + track.name + "\"");
				return true;
			});

			std::erase_if(track.plugins, [&](const Plugin& plugin) {
				if (is_usable(plugin) && claim(plugin.id.value))
					return false;

				problems.add("Skipped a broken plugin on track \"" + track.name + "\"");
				return true;
			});
		}

		drop_broken_routes(project, problems);

		const auto highest = ids.empty() ? 0 : *ids.rbegin();
		project.next_id = std::max(project.next_id, highest + 1);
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

	juce::var write_grid(const Grid& grid)
	{
		Object object = new juce::DynamicObject();
		object->setProperty("snap", grid.snap);
		object->setProperty("adaptive", grid.adaptive);
		object->setProperty("density", grid.density);
		object->setProperty("division", grid_division_name(grid.division));
		object->setProperty("triplets", grid.triplets);
		return object.get();
	}

	Grid read_grid(const juce::var& object)
	{
		const Grid defaults;
		Grid grid;
		grid.snap = (bool) read(object, "snap", defaults.snap);
		grid.adaptive = (bool) read(object, "adaptive", defaults.adaptive);
		grid.density = std::clamp((int) read(object, "density", defaults.density), Grid::MIN_DENSITY, Grid::MAX_DENSITY);
		grid.division = parse_grid_division(read(object, "division", "").toString()).value_or(defaults.division);
		grid.triplets = (bool) read(object, "triplets", defaults.triplets);
		return grid;
	}

	juce::var write_loop_range(const LoopRange& loop)
	{
		Object object = new juce::DynamicObject();
		object->setProperty("enabled", loop.enabled);
		object->setProperty("start", (juce::int64) loop.start);
		object->setProperty("end", (juce::int64) loop.end);
		return object.get();
	}

	LoopRange read_loop_range(const juce::var& object)
	{
		const LoopRange defaults;
		LoopRange loop;
		loop.enabled = (bool) read(object, "enabled", defaults.enabled);
		loop.start = (std::int64_t) (juce::int64) read(object, "start", (juce::int64) defaults.start);
		loop.end = (std::int64_t) (juce::int64) read(object, "end", (juce::int64) defaults.end);
		return loop;
	}
}

juce::String write_project(const Project& project, const juce::String& app_version)
{
	juce::Array<juce::var> tracks;

	for (const auto& track : project.tracks)
		tracks.add(write_track(track));

	juce::Array<juce::var> buses;

	for (const auto& bus : project.buses)
		buses.add(write_track(bus));

	Object tempo = new juce::DynamicObject();
	tempo->setProperty("quarter-notes-per-minute", project.tempo.quarter_notes_per_minute);
	tempo->setProperty("time-signature", juce::Array<juce::var>{project.tempo.signature.beats_per_bar, project.tempo.signature.beat_unit});

	Object root = new juce::DynamicObject();
	root->setProperty("format", PROJECT_FORMAT);
	root->setProperty("app-version", app_version);
	root->setProperty("sample-rate", project.sample_rate);
	root->setProperty("tempo", tempo.get());
	root->setProperty("metronome", project.metronome);
	root->setProperty("count-in", project.count_in);
	root->setProperty("loop", write_loop_range(project.loop));
	root->setProperty("grid", write_grid(project.grid));
	root->setProperty("shows-buses", project.shows_buses);
	root->setProperty("master-volume-db", project.master_volume_db);
	root->setProperty("next-id", project.next_id);
	root->setProperty("master", write_master(project.master));
	root->setProperty("tracks", tracks);
	root->setProperty("buses", buses);
	return juce::JSON::toString(root.get());
}

std::optional<LoadedProject> read_project(const juce::String& text)
{
	const auto json = juce::JSON::parse(text);

	if (json.getDynamicObject() == nullptr)
		return std::nullopt;

	LoadedProject loaded;
	auto& project = loaded.project;
	const auto tempo = read(json, "tempo", juce::var());
	const auto signature = read(tempo, "time-signature", juce::var());

	loaded.newer_format = (int) read(json, "format", PROJECT_FORMAT) > PROJECT_FORMAT;
	project.sample_rate = (double) read(json, "sample-rate", 0.0);
	project.tempo.quarter_notes_per_minute = std::clamp((double) read(tempo, "quarter-notes-per-minute", 120.0), Project::MIN_TEMPO, Project::MAX_TEMPO);

	if (const auto* parts = signature.getArray(); parts != nullptr && parts->size() == 2)
		project.tempo.signature = parse_time_signature(juce::String((int) (*parts)[0]) + "/" + juce::String((int) (*parts)[1])).value_or(TimeSignature{});

	project.metronome = (bool) read(json, "metronome", true);
	project.count_in = (bool) read(json, "count-in", false);
	project.loop = read_loop_range(read(json, "loop", juce::var()));
	project.grid = read_grid(read(json, "grid", juce::var()));
	project.shows_buses = (bool) read(json, "shows-buses", false);
	project.master_volume_db = (float) read(json, "master-volume-db", 0.0);
	project.next_id = (int) read(json, "next-id", 1);

	if (const auto* tracks = read(json, "tracks", juce::var()).getArray())
		for (const auto& track : *tracks)
			project.tracks.push_back(read_main_track(track));

	if (const auto* buses = read(json, "buses", juce::var()).getArray())
		for (const auto& bus : *buses)
			project.buses.push_back(read_bus(bus));

	project.master = read_master(read(json, "master", juce::var()));

	keep_valid_parts(project, loaded.problems);
	return loaded;
}
