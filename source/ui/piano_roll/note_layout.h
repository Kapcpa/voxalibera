#pragma once

#include "ui/timeline/timeline_layout.h"

struct NoteLayout
{
	static constexpr int ROW_HEIGHT = 12;
	static constexpr int ALL_ROWS_HEIGHT = (Note::MAX_PITCH + 1) * ROW_HEIGHT;

	NoteLayout(const AppContext& context, const TimelineViewport& viewport, const ClipId& clip_id);

	const MidiClip* clip() const { return time.context.project.find_midi_clip(clip_id); }
	const Track* track() const { return time.context.project.find_track_of(clip_id); }
	int pitch_at(float y) const;
	float top_of(int pitch) const;
	juce::Rectangle<float> area_of(const MidiClip& clip, const Note& note) const;
	const Note* note_at(juce::Point<float> position) const;
	std::vector<ClipNoteId> notes_in(juce::Rectangle<float> area) const;
	std::int64_t snapped(double tick, const juce::ModifierKeys& modifiers) const;
	std::int64_t cell_start_at(float x, const juce::ModifierKeys& modifiers) const;
	double tick_under(float x) const;

	const ClipId& clip_id;
	TimelineLayout time;
};

bool is_black_key(int pitch);
juce::String pitch_name(int pitch);
juce::Colour note_colour(const Track& track, float velocity);
