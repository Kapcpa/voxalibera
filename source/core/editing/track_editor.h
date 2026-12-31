#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

struct TrackSettings
{
	juce::String name;
	TrackChannels channels = TrackChannels::mono;
	TrackInput input;
	TrackKind kind = TrackKind::audio;
	TrackMidiInput midi_input{};
};

class TrackEditor
{
public:
	TrackEditor(Project& project, EditHistory& edits, Selection& selection);

	TrackId add(Edit& edit, const TrackSettings& settings);
	TrackId add(const TrackSettings& settings);
	void change_settings(TrackId id, const TrackSettings& settings);
	void set_midi_input(TrackId id, const TrackMidiInput& input);
	void remove_selected();
	void rename(TrackId id, const juce::String& name);
	void move_selected(int direction);
	void move(TrackId id, size_t position);
	void set_colour(TrackId id, std::uint32_t colour);
	void set_volume(TrackId id, float volume_db);
	void set_pan(TrackId id, float pan);
	void set_master_volume(float volume_db);
	void toggle(TrackId id, bool Track::* flag, const juce::String& action_name);
	void toggle_selected(bool Track::* flag, const juce::String& action_name);
	juce::String next_default_name(TrackKind kind = TrackKind::audio) const;

private:
	size_t insert_position() const;

	Project& project;
	EditHistory& edits;
	Selection& selection;
};
