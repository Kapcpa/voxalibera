#pragma once

#include "engine/playback/automation_curve.h"
#include "engine/time/musical_grid.h"

#include <algorithm>
#include <juce_core/juce_core.h>

#include <array>
#include <cmath>
#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

template <typename Tag>
struct Id
{
	int value = 0;

	bool is_valid() const { return value > 0; }
	auto operator<=>(const Id&) const = default;
};

using TrackId = Id<struct TrackTag>;
using PluginId = Id<struct PluginTag>;
using ClipId = Id<struct ClipTag>;
using PatternId = Id<struct PatternTag>;
using NoteId = Id<struct NoteTag>;

struct Clip
{
	ClipId id;
	juce::String file;
	std::int64_t start = 0;
	std::int64_t source_offset = 0;
	std::int64_t length = 0;
	std::int64_t source_length = 0;
	float gain_db = 0.0f;
	int lane = 0;
	bool active = true;
	std::int64_t fade_in = 0;
	std::int64_t fade_out = 0;

	std::int64_t end() const { return start + length; }
};

struct DrumSample
{
	static constexpr int FIRST_PITCH = 36;
	static constexpr int NO_CHOKE = 0;

	juce::String file;
	int pitch = FIRST_PITCH;
	float tune = 0.0f;
	float decay = 1.0f;
	int choke_group = NO_CHOKE;

	bool operator==(const DrumSample&) const = default;
};

struct Note
{
	static constexpr int MAX_PITCH = 127;
	static constexpr int MAX_REPEATS = 8;

	std::int64_t position = 0;
	std::int64_t length = 0;
	int pitch = 0;
	float velocity = 1.0f;
	float tune = 0.0f;
	float pan = 0.0f;
	float decay = 0.0f;
	int repeats = 1;
	std::array<float, MAX_REPEATS> accents{};
	std::int64_t offset = 0;
	NoteId id = {};
	bool is_slide = false;

	std::int64_t end() const { return position + length; }
	std::int64_t limited_offset(std::int64_t wanted) const { return std::clamp(wanted, std::max(-position, -length / 2), length / 2); }
	float velocity_of(int repeat) const { return repeats == 1 ? velocity : std::clamp(velocity + accents[(size_t) repeat], 0.0f, 1.0f); }
	bool operator==(const Note&) const = default;
};

struct Pattern
{
	static constexpr float NO_SWING = 0.5f;
	static constexpr float MAX_SWING = 0.75f;

	PatternId id;
	juce::String name;
	std::int64_t length = 0;
	float swing = NO_SWING;
	GridDivision division = GridDivision::sixteenth;
	bool triplets = false;
	std::vector<Note> notes;
};

struct Step
{
	PatternId pattern;
	int pitch = 0;
	std::int64_t position = 0;

	bool operator==(const Step&) const = default;
};

struct PatternClip
{
	ClipId id;
	PatternId pattern;
	std::int64_t start = 0;
	std::int64_t offset = 0;
	std::int64_t length = 0;

	std::int64_t end() const { return start + length; }
};

struct MidiClip
{
	static constexpr std::int64_t MIN_LENGTH = TICKS_PER_BEAT / 8;
	static constexpr int MAX_VELOCITY = 127;

	ClipId id;
	std::int64_t start = 0;
	std::int64_t offset = 0;
	std::int64_t length = 0;
	std::vector<Note> notes;
	int velocity_offset = 0;
	int lane = 0;
	bool active = true;

	std::int64_t end() const { return start + length; }
	int velocity_of(const Note& note) const { return std::clamp((int) std::lround(note.velocity * MAX_VELOCITY) + velocity_offset, 1, MAX_VELOCITY); }
	bool plays(const Note& note) const { return note.position >= offset && note.position < offset + length; }
	std::int64_t end_of(const Note& note) const { return std::min(note.position + note.length, offset + length); }
	std::int64_t song_tick(const Note& note) const { return start + note.position - offset; }
	const Note* find_note(NoteId note) const;
	void number_notes();
};

struct ClipNoteId
{
	ClipId clip;
	NoteId note;

	bool operator==(const ClipNoteId&) const = default;
};

struct TrackColour
{
	const char* name;
	std::uint32_t argb;
};

inline constexpr std::array<TrackColour, 8> TRACK_COLOURS{{
	{"Orange", 0xffd9813b},
	{"Blue", 0xff5b8def},
	{"Green", 0xff4fb37a},
	{"Pink", 0xffc75c9a},
	{"Yellow", 0xffd4b84a},
	{"Teal", 0xff58b8c4},
	{"Purple", 0xff9b7be0},
	{"Red", 0xffe0675c},
}};

enum class TrackKind
{
	audio,
	drum_rack,
	instrument,
};

enum class TrackChannels
{
	mono,
	stereo,
};

struct TrackInput
{
	static constexpr int NONE = -1;

	int first_channel = 0;

	bool is_connected() const { return first_channel != NONE; }
	bool operator==(const TrackInput&) const = default;
};

struct TrackMidiInput
{
	enum class Kind
	{
		all,
		device,
		none,
	};

	Kind kind = Kind::all;
	juce::String device;

	bool hears(const juce::String& name) const { return kind == Kind::all || (kind == Kind::device && device == name); }
	bool operator==(const TrackMidiInput&) const = default;
};

struct Plugin
{
	PluginId id;
	juce::String format;
	juce::String identifier;
	juce::String name;
	juce::String manufacturer;
	juce::String version;
	bool bypass = false;
	juce::MemoryBlock state;
	std::map<juce::String, AutomationCurve> automation;
};

inline constexpr TrackId MASTER_TRACK{-1};

struct Send
{
	TrackId bus;
	float level_db = 0.0f;
	bool pre_fader = false;
	AutomationCurve automation = {};

	bool operator==(const Send&) const = default;
};

struct ParameterAddress
{
	enum class Kind
	{
		volume,
		pan,
		send,
		effect,
	};

	Kind kind = Kind::volume;
	TrackId track;
	TrackId bus;
	PluginId plugin;
	juce::String parameter;

	static ParameterAddress volume_of(TrackId track) { return {Kind::volume, track, {}, {}, {}}; }
	static ParameterAddress pan_of(TrackId track) { return {Kind::pan, track, {}, {}, {}}; }
	static ParameterAddress send_of(TrackId track, TrackId bus) { return {Kind::send, track, bus, {}, {}}; }
	static ParameterAddress effect_of(PluginId plugin, const juce::String& parameter) { return {Kind::effect, {}, {}, plugin, parameter}; }

	bool operator==(const ParameterAddress&) const = default;
};

struct Track
{
	static constexpr float MIN_VOLUME_DB = -60.0f;
	static constexpr float MAX_VOLUME_DB = 6.0f;
	static constexpr int DEFAULT_BEND_RANGE = 2;
	static constexpr int MAX_BEND_RANGE = 48;

	TrackId id;
	TrackKind kind = TrackKind::audio;
	juce::String name;
	std::uint32_t colour = 0;
	TrackChannels channels = TrackChannels::mono;
	TrackInput input;
	TrackMidiInput midi_input;
	bool armed = false;
	bool mute = false;
	bool solo = false;
	bool plugins_bypassed = false;
	bool expanded = false;
	bool shows_sounds = true;
	float volume_db = 0.0f;
	float pan = 0.0f;
	std::vector<Clip> clips;
	std::optional<Plugin> instrument;
	std::vector<Plugin> plugins;
	TrackId output = MASTER_TRACK;
	std::vector<Send> sends;
	AutomationCurve volume_automation;
	AutomationCurve pan_automation;
	std::vector<ParameterAddress> automation_lanes;
	DrumSample sample;
	std::vector<Track> sounds;
	std::vector<Pattern> patterns;
	std::vector<PatternClip> pattern_clips;
	std::vector<MidiClip> midi_clips;
	int bend_range = DEFAULT_BEND_RANGE;
};

Track master_track();
std::vector<Plugin*> plugins_of(Track& track);
std::vector<const Plugin*> plugins_of(const Track& track);
bool is_instrument(const Track& track, PluginId id);
bool bends_by_wheel(const Track& track);
int channel_count(TrackChannels channels);
juce::String describe_channels(TrackChannels channels);
juce::String describe_input(const TrackInput& input, TrackChannels channels);
juce::String describe_midi_input(const TrackMidiInput& input);

struct LoopRange
{
	bool enabled = false;
	std::int64_t start = 0;
	std::int64_t end = 0;
};

struct Project
{
	static constexpr double MIN_TEMPO = 20.0;
	static constexpr double MAX_TEMPO = 300.0;
	static constexpr int NOT_FOUND = -1;

	Track* find_track(TrackId id);
	const Track* find_track(TrackId id) const;
	int index_of(TrackId id) const;
	bool is_bus(TrackId id) const;
	bool is_audio_track(TrackId id) const;
	bool is_instrument_track(TrackId id) const;
	bool has_input(TrackId id) const { return is_audio_track(id) || is_instrument_track(id); }
	Clip* find_clip(ClipId id);
	const Clip* find_clip(ClipId id) const;
	Track* find_track_of(ClipId id);
	const Track* find_track_of(ClipId id) const;
	Plugin* find_plugin(PluginId id);
	const Plugin* find_plugin(PluginId id) const;
	Track* find_track_of(PluginId id);
	const Track* find_rack_of(TrackId sound) const;
	Pattern* find_pattern(PatternId id);
	const Pattern* find_pattern(PatternId id) const;
	const Track* find_track_of(PatternId id) const;
	PatternClip* find_pattern_clip(ClipId id);
	const PatternClip* find_pattern_clip(ClipId id) const;
	MidiClip* find_midi_clip(ClipId id);
	const MidiClip* find_midi_clip(ClipId id) const;
	bool has_clip(ClipId id) const { return find_clip(id) != nullptr || find_pattern_clip(id) != nullptr || find_midi_clip(id) != nullptr; }
	std::vector<Track*> chain_owners();
	std::vector<const Track*> chain_owners() const;
	TrackId allocate_track_id();
	ClipId allocate_clip_id();
	PluginId allocate_plugin_id();
	PatternId allocate_pattern_id();

	juce::File folder;
	double sample_rate = 0.0;
	Tempo tempo;
	bool metronome = true;
	bool count_in = false;
	LoopRange loop;
	Grid grid;
	bool shows_buses = false;
	float master_volume_db = 0.0f;
	std::vector<Track> tracks;
	std::vector<Track> buses;
	Track master = master_track();
	int next_id = 1;
	int revision = 0;
};

const Note* find_note(const Project& project, const Step& step);
double timeline_rate(const Project& project, double device_rate);
std::int64_t project_end(const Project& project, double device_rate);
juce::StringArray sample_files(const Project& project);
