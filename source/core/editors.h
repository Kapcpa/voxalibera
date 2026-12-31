#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

struct Clipboard;
struct CopiedClip;
struct CopiedPatternClip;

struct TrackSettings
{
	juce::String name;
	TrackChannels channels = TrackChannels::mono;
	TrackInput input;
};

class TrackEditor
{
public:
	TrackEditor(Project& project, EditHistory& edits, Selection& selection);

	TrackId add(Edit& edit, const TrackSettings& settings);
	TrackId add(const TrackSettings& settings);
	void change_settings(TrackId id, const TrackSettings& settings);
	TrackId add_bus();
	void remove_selected();
	void rename(TrackId id, const juce::String& name);
	void move_selected(int direction);
	void move(TrackId id, size_t position);
	void set_colour(TrackId id, std::uint32_t colour);
	void set_volume(TrackId id, float volume_db);
	void set_pan(TrackId id, float pan);
	void set_output(const std::vector<TrackId>& ids, TrackId target);
	void set_output_to_new_bus(std::vector<TrackId> ids);
	void add_send(const std::vector<TrackId>& ids, TrackId bus);
	void add_send_to_new_bus(std::vector<TrackId> ids);
	void remove_send(TrackId id, TrackId bus);
	void set_send_level(TrackId id, TrackId bus, float level_db);
	void toggle_send_pre_fader(TrackId id, TrackId bus);
	void set_master_volume(float volume_db);
	void toggle(TrackId id, bool Track::* flag, const juce::String& action_name);
	void toggle_selected(bool Track::* flag, const juce::String& action_name);
	juce::String next_default_name() const;

	PluginId add_plugin(TrackId id, const Plugin& plugin);
	PluginId insert_plugin(TrackId id, const Plugin& plugin, size_t position);
	void remove_plugin(PluginId id);
	void move_plugin(PluginId id, TrackId target, size_t position);
	void toggle_plugin_bypass(PluginId id);

private:
	size_t insert_position() const;
	Track new_bus() const;
	void connect_outputs(Edit& edit, const std::vector<TrackId>& ids, TrackId target);
	void connect_sends(Edit& edit, const std::vector<TrackId>& ids, TrackId bus);
	void detach_bus(Edit& edit, const Track& bus);
	void change_send(TrackId id, TrackId bus, const juce::String& action_name, const juce::String& merge_key, const std::function<void(Send&)>& change);

	Project& project;
	EditHistory& edits;
	Selection& selection;
};

struct ClipMove
{
	std::int64_t delta = 0;
	int track_offset = 0;

	bool is_empty() const { return delta == 0 && track_offset == 0; }
};

class ClipEditor
{
public:
	ClipEditor(Project& project, EditHistory& edits, Selection& selection);

	ClipMove limit_move(ClipMove move, double device_rate) const;
	void move_selected(ClipMove move, double device_rate);
	void remove_selected();
	void split_selected(std::int64_t position, double device_rate);
	void comp(TrackId track, int lane, std::int64_t start, std::int64_t end);
	void choose_take(ClipId id);
	void keep_comp(TrackId track);
	void set_gain(ClipId id, float gain_db);
	void set_fade_in(ClipId id, std::int64_t fade_in);
	void set_fade_out(ClipId id, std::int64_t fade_out);
	void set_trim_left(ClipId id, std::int64_t trim_left);
	void set_trim_right(ClipId id, std::int64_t trim_right);
	void paste_clips(const Clipboard& clipboard, std::int64_t position, double device_rate);
	void duplicate_selected(double device_rate);

private:
	bool can_land(int track_offset) const;
	std::vector<ClipId> add_copies(Edit& edit, const std::vector<CopiedClip>& copies, std::int64_t offset);
	std::vector<ClipId> add_pattern_copies(Edit& edit, const std::vector<CopiedPatternClip>& copies, std::int64_t tick_offset);
	void select_only(std::vector<ClipId> ids);
	void forget_inactive();

	Project& project;
	EditHistory& edits;
	Selection& selection;
};
