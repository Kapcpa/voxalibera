#include "ui/piano_roll/note_layout.h"

#include "ui/theme.h"

#include <cmath>

namespace
{
	constexpr float NARROWEST_NOTE = 3.0f;
	constexpr float SOFTEST_SHARE = 0.3f;
	constexpr int OCTAVE_OF_MIDDLE_C = 4;
}

NoteLayout::NoteLayout(const AppContext& context, const TimelineViewport& viewport, const ClipId& clip_id) : clip_id(clip_id), time{context, viewport}
{
}

int NoteLayout::pitch_at(float y) const
{
	return Note::MAX_PITCH - (int) std::floor((y + (float) time.viewport.scroll_y) / (float) ROW_HEIGHT);
}

float NoteLayout::top_of(int pitch) const
{
	return (float) ((Note::MAX_PITCH - pitch) * ROW_HEIGHT - time.viewport.scroll_y);
}

juce::Rectangle<float> NoteLayout::area_of(const MidiClip& clip, const Note& note) const
{
	const auto start = clip.song_tick(note);
	const auto left = time.tick_to_x(start);
	return {left, top_of(note.pitch), std::max(NARROWEST_NOTE, time.tick_to_x(start + note.length) - left), (float) ROW_HEIGHT};
}

const Note* NoteLayout::note_at(juce::Point<float> position) const
{
	const auto* shown = clip();
	const Note* found = nullptr;

	if (shown == nullptr)
		return nullptr;

	for (const auto& note : shown->notes)
		if (area_of(*shown, note).contains(position) && (found == nullptr || !time.context.selection.contains(ClipNoteId{clip_id, found->id})))
			found = &note;

	return found;
}

std::vector<ClipNoteId> NoteLayout::notes_in(juce::Rectangle<float> area) const
{
	std::vector<ClipNoteId> found;

	if (const auto* shown = clip())
		for (const auto& note : shown->notes)
			if (area_of(*shown, note).intersects(area))
				found.push_back({clip_id, note.id});

	return found;
}

double NoteLayout::tick_under(float x) const
{
	return time.viewport.x_to_beat(x) * TICKS_PER_BEAT;
}

std::int64_t NoteLayout::snapped(double tick, const juce::ModifierKeys& modifiers) const
{
	return std::llround(std::max(0.0, time.snap(tick / TICKS_PER_BEAT, modifiers)) * TICKS_PER_BEAT);
}

std::int64_t NoteLayout::cell_start_at(float x, const juce::ModifierKeys& modifiers) const
{
	const auto snaps = time.context.project.grid.snap && !modifiers.isCommandDown();
	return snapped(tick_under(x) - (snaps ? (double) time.grid_step() / 2.0 : 0.0), modifiers);
}

bool is_black_key(int pitch)
{
	return juce::MidiMessage::isMidiNoteBlack(pitch);
}

juce::String pitch_name(int pitch)
{
	return juce::MidiMessage::getMidiNoteName(pitch, true, true, OCTAVE_OF_MIDDLE_C);
}

juce::Colour note_colour(const Track& track, float velocity)
{
	return theme::PANEL_BORDER.interpolatedWith(juce::Colour(track.colour), SOFTEST_SHARE + (1.0f - SOFTEST_SHARE) * velocity);
}
