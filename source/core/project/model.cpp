#include "core/project/model.h"

#include "engine/plugins/builtin/builtin_plugins.h"

#include <algorithm>

namespace
{
	constexpr std::uint32_t MASTER_COLOUR = 0xff6c7078;

	template <typename Clips>
	bool has_id(const Clips& clips, ClipId id)
	{
		return std::ranges::any_of(clips, [id](const auto& clip) { return clip.id == id; });
	}
}

const Note* MidiClip::find_note(NoteId note) const
{
	const auto found = std::ranges::find(notes, note, &Note::id);
	return found == notes.end() ? nullptr : &*found;
}

void MidiClip::number_notes()
{
	auto last = NoteId{};

	for (const auto& note : notes)
		last = std::max(last, note.id);

	for (auto& note : notes)
		if (!note.id.is_valid())
			note.id = NoteId{++last.value};
}

Track master_track()
{
	Track master;
	master.id = MASTER_TRACK;
	master.name = "Master";
	master.colour = MASTER_COLOUR;
	master.channels = TrackChannels::stereo;
	master.input = TrackInput{TrackInput::NONE};
	return master;
}

std::vector<Plugin*> plugins_of(Track& track)
{
	std::vector<Plugin*> plugins;

	if (track.instrument)
		plugins.push_back(&*track.instrument);

	for (auto& plugin : track.plugins)
		plugins.push_back(&plugin);

	return plugins;
}

std::vector<const Plugin*> plugins_of(const Track& track)
{
	std::vector<const Plugin*> plugins;

	if (track.instrument)
		plugins.push_back(&*track.instrument);

	for (const auto& plugin : track.plugins)
		plugins.push_back(&plugin);

	return plugins;
}

bool is_instrument(const Track& track, PluginId id)
{
	return track.instrument && track.instrument->id == id;
}

bool bends_by_wheel(const Track& track)
{
	return track.instrument && track.instrument->format != BUILTIN_FORMAT;
}

int channel_count(TrackChannels channels)
{
	return channels == TrackChannels::stereo ? 2 : 1;
}

juce::String describe_channels(TrackChannels channels)
{
	return channels == TrackChannels::stereo ? "Stereo" : "Mono";
}

juce::String describe_input(const TrackInput& input, TrackChannels channels)
{
	if (!input.is_connected())
		return "No input";

	const auto first = input.first_channel + 1;
	return channels == TrackChannels::stereo ? "In " + juce::String(first) + "+" + juce::String(first + 1) : "In " + juce::String(first);
}

juce::String describe_midi_input(const TrackMidiInput& input)
{
	switch (input.kind) {
		case TrackMidiInput::Kind::all:
			return "All MIDI inputs";
		case TrackMidiInput::Kind::device:
			return input.device;
		case TrackMidiInput::Kind::none:
			break;
	}

	return "No MIDI input";
}

Track* Project::find_track(TrackId id)
{
	for (auto* track : chain_owners())
		if (track->id == id)
			return track;

	return nullptr;
}

const Track* Project::find_track(TrackId id) const
{
	for (auto* track : chain_owners())
		if (track->id == id)
			return track;

	return nullptr;
}

int Project::index_of(TrackId id) const
{
	for (size_t position = 0; position < tracks.size(); ++position)
		if (tracks[position].id == id)
			return (int) position;

	return NOT_FOUND;
}

bool Project::is_audio_track(TrackId id) const
{
	const auto index = index_of(id);
	return index != NOT_FOUND && tracks[(size_t) index].kind == TrackKind::audio;
}

bool Project::is_instrument_track(TrackId id) const
{
	const auto index = index_of(id);
	return index != NOT_FOUND && tracks[(size_t) index].kind == TrackKind::instrument;
}

bool Project::is_bus(TrackId id) const
{
	return std::ranges::find(buses, id, &Track::id) != buses.end();
}

TrackId Project::allocate_track_id()
{
	return TrackId{next_id++};
}

Clip* Project::find_clip(ClipId id)
{
	for (auto& track : tracks)
		for (auto& clip : track.clips)
			if (clip.id == id)
				return &clip;

	return nullptr;
}

const Clip* Project::find_clip(ClipId id) const
{
	for (const auto& track : tracks)
		for (const auto& clip : track.clips)
			if (clip.id == id)
				return &clip;

	return nullptr;
}

Track* Project::find_track_of(ClipId id)
{
	for (auto& track : tracks)
		if (has_id(track.clips, id) || has_id(track.midi_clips, id))
			return &track;

	return nullptr;
}

const Track* Project::find_track_of(ClipId id) const
{
	for (const auto& track : tracks)
		if (has_id(track.clips, id) || has_id(track.midi_clips, id))
			return &track;

	return nullptr;
}

std::vector<Track*> Project::chain_owners()
{
	std::vector<Track*> owners;

	for (auto& track : tracks) {
		owners.push_back(&track);

		for (auto& sound : track.sounds)
			owners.push_back(&sound);
	}

	for (auto& bus : buses)
		owners.push_back(&bus);

	owners.push_back(&master);
	return owners;
}

std::vector<const Track*> Project::chain_owners() const
{
	std::vector<const Track*> owners;

	for (const auto& track : tracks) {
		owners.push_back(&track);

		for (const auto& sound : track.sounds)
			owners.push_back(&sound);
	}

	for (const auto& bus : buses)
		owners.push_back(&bus);

	owners.push_back(&master);
	return owners;
}

Plugin* Project::find_plugin(PluginId id)
{
	for (auto* track : chain_owners())
		for (auto* plugin : plugins_of(*track))
			if (plugin->id == id)
				return plugin;

	return nullptr;
}

const Plugin* Project::find_plugin(PluginId id) const
{
	for (const auto* track : chain_owners())
		for (const auto* plugin : plugins_of(*track))
			if (plugin->id == id)
				return plugin;

	return nullptr;
}

Track* Project::find_track_of(PluginId id)
{
	for (auto* track : chain_owners())
		for (const auto* plugin : plugins_of(*track))
			if (plugin->id == id)
				return track;

	return nullptr;
}

const Track* Project::find_rack_of(TrackId sound) const
{
	for (const auto& track : tracks)
		if (std::ranges::find(track.sounds, sound, &Track::id) != track.sounds.end())
			return &track;

	return nullptr;
}

const Track* Project::find_track_of(PatternId id) const
{
	for (const auto& track : tracks)
		if (std::ranges::find(track.patterns, id, &Pattern::id) != track.patterns.end())
			return &track;

	return nullptr;
}

Pattern* Project::find_pattern(PatternId id)
{
	for (auto& track : tracks)
		for (auto& pattern : track.patterns)
			if (pattern.id == id)
				return &pattern;

	return nullptr;
}

PatternClip* Project::find_pattern_clip(ClipId id)
{
	for (auto& track : tracks)
		for (auto& clip : track.pattern_clips)
			if (clip.id == id)
				return &clip;

	return nullptr;
}

const Pattern* Project::find_pattern(PatternId id) const
{
	for (const auto& track : tracks)
		for (const auto& pattern : track.patterns)
			if (pattern.id == id)
				return &pattern;

	return nullptr;
}

const PatternClip* Project::find_pattern_clip(ClipId id) const
{
	for (const auto& track : tracks)
		for (const auto& clip : track.pattern_clips)
			if (clip.id == id)
				return &clip;

	return nullptr;
}

MidiClip* Project::find_midi_clip(ClipId id)
{
	for (auto& track : tracks)
		for (auto& clip : track.midi_clips)
			if (clip.id == id)
				return &clip;

	return nullptr;
}

const MidiClip* Project::find_midi_clip(ClipId id) const
{
	for (const auto& track : tracks)
		for (const auto& clip : track.midi_clips)
			if (clip.id == id)
				return &clip;

	return nullptr;
}

ClipId Project::allocate_clip_id()
{
	return ClipId{next_id++};
}

PluginId Project::allocate_plugin_id()
{
	return PluginId{next_id++};
}

PatternId Project::allocate_pattern_id()
{
	return PatternId{next_id++};
}

const Note* find_note(const Project& project, const Step& step)
{
	const auto* pattern = project.find_pattern(step.pattern);

	if (pattern == nullptr)
		return nullptr;

	const auto found = std::ranges::find_if(pattern->notes, [&](const Note& note) { return note.pitch == step.pitch && note.position == step.position; });
	return found == pattern->notes.end() ? nullptr : &*found;
}

double timeline_rate(const Project& project, double device_rate)
{
	return project.sample_rate > 0.0 ? project.sample_rate : device_rate;
}

std::int64_t project_end(const Project& project, double device_rate)
{
	std::int64_t end = 0;

	for (const auto& track : project.tracks)
		for (const auto& clip : track.clips)
			end = std::max(end, clip.end());

	for (const auto& track : project.tracks)
		for (const auto& clip : track.pattern_clips)
			end = std::max(end, ticks_to_samples(clip.end(), project.tempo, timeline_rate(project, device_rate)));

	for (const auto& track : project.tracks)
		for (const auto& clip : track.midi_clips)
			end = std::max(end, ticks_to_samples(clip.end(), project.tempo, timeline_rate(project, device_rate)));

	return end;
}

juce::StringArray sample_files(const Project& project)
{
	juce::StringArray files;

	for (const auto& track : project.tracks)
		for (const auto& sound : track.sounds)
			if (sound.sample.file.isNotEmpty())
				files.addIfNotAlreadyThere(sound.sample.file);

	return files;
}
