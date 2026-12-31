#include "core/saving/project_file.h"

#include "core/project/routing.h"
#include "core/saving/project_json.h"
#include "core/saving/track_json.h"

#include <algorithm>
#include <optional>
#include <set>

namespace
{
	using namespace project_json;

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

			std::erase_if(track.midi_clips, [&](const MidiClip& clip) {
				if (clip.start >= 0 && clip.length > 0 && claim(clip.id.value))
					return false;

				problems.add("Skipped a broken MIDI clip on track \"" + track.name + "\"");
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

			if (track.instrument && !(is_usable(*track.instrument) && claim(track.instrument->id.value))) {
				problems.add("Skipped a broken instrument on track \"" + track.name + "\"");
				track.instrument.reset();
			}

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
			project.tracks.push_back(read_track(track));

	if (const auto* buses = read(json, "buses", juce::var()).getArray())
		for (const auto& bus : *buses)
			project.buses.push_back(read_bus(bus));

	project.master = read_master(read(json, "master", juce::var()));

	keep_valid_parts(project, loaded.problems);
	return loaded;
}
