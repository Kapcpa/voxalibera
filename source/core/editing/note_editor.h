#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

#include <functional>
#include <vector>

struct Clipboard;

struct VelocityLine
{
	double start = 0.0;
	double end = 0.0;
	float start_velocity = 0.0f;
	float end_velocity = 0.0f;
	double reach = 0.0;

	float at(double tick) const;
	bool covers(double tick) const;
};

class NoteEditor
{
public:
	static constexpr float NEW_VELOCITY = 0.8f;
	static constexpr float MIN_VELOCITY = 1.0f / MidiClip::MAX_VELOCITY;
	static constexpr std::int64_t MIN_LENGTH = TICKS_PER_BEAT / 16;
	static constexpr int NEW_CLIP_BARS = 4;

	NoteEditor(Project& project, EditHistory& edits, Selection& selection);

	ClipId add_clip(TrackId track, std::int64_t tick);
	NoteId add_note(ClipId clip, std::int64_t song_tick, std::int64_t length, int pitch);
	void begin_gesture();
	void move_selected(std::int64_t ticks, int semitones);
	void move_starts(std::int64_t ticks);
	void move_ends(std::int64_t ticks);
	void change_velocities(float change);
	void begin_velocity_line(ClipId clip);
	void draw_velocity_line(const VelocityLine& line);
	void toggle_slides();
	void set_bend_range(TrackId track, int semitones);
	void nudge_selected(std::int64_t ticks, int semitones);
	void quantize(ClipId clip, std::int64_t grid_step, float strength);
	void duplicate_selected(std::int64_t grid_step);
	void paste(const Clipboard& clipboard, ClipId clip, std::int64_t song_tick);
	void remove(const ClipNoteId& note);
	void remove_selected();

private:
	void hold_selected();
	void change_held(const juce::String& action_name, const juce::String& merge_key, const std::function<void(Note&)>& change);
	void add_copies(const juce::String& action_name, ClipId clip, std::vector<Note> copies, std::int64_t ticks);
	juce::String gesture_key(const juce::String& name) const;

	Project& project;
	EditHistory& edits;
	Selection& selection;
	ClipId held_clip;
	std::vector<Note> held;
	int gesture = 0;
};
