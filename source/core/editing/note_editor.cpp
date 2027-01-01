#include "core/editing/note_editor.h"

#include "core/clipboard.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace
{
	std::int64_t quantized_start(const MidiClip& clip, std::int64_t start, std::int64_t grid_step, const TimeSignature& signature)
	{
		const auto snapped = [&](std::int64_t tick) { return std::llround(snap_to_grid((double) tick / TICKS_PER_BEAT, grid_step, signature) * TICKS_PER_BEAT); };
		auto target = snapped(start);

		if (target >= clip.end())
			target = snapped(target - grid_step);

		return std::max<std::int64_t>(clip.start, target);
	}

	void sort_by_position(std::vector<Note>& notes)
	{
		std::ranges::stable_sort(notes, {}, &Note::position);
	}

	struct FreePlace
	{
		std::int64_t start = 0;
		std::int64_t length = 0;
	};

	FreePlace free_place(const Track& track, std::int64_t start, std::int64_t length)
	{
		auto clips = track.midi_clips;
		std::ranges::sort(clips, {}, &MidiClip::start);

		for (const auto& clip : clips)
			if (clip.start <= start && clip.end() > start)
				start = clip.end();

		for (const auto& clip : clips)
			if (clip.start > start)
				length = std::min(length, clip.start - start);

		return {start, std::max(length, MidiClip::MIN_LENGTH)};
	}
}

float VelocityLine::at(double tick) const
{
	const auto length = end - start;
	const auto share = std::abs(length) < 1.0 ? 1.0 : std::clamp((tick - start) / length, 0.0, 1.0);
	return start_velocity + (end_velocity - start_velocity) * (float) share;
}

bool VelocityLine::covers(double tick) const
{
	return tick >= std::min(start, end) - reach && tick <= std::max(start, end) + reach;
}

NoteEditor::NoteEditor(Project& project, EditHistory& edits, Selection& selection) : project(project), edits(edits), selection(selection)
{
}

ClipId NoteEditor::add_clip(TrackId track_id, std::int64_t tick)
{
	if (!project.is_instrument_track(track_id))
		return {};

	const auto bar = ticks_per_bar(project.tempo.signature);
	const auto place = free_place(*project.find_track(track_id), tick / bar * bar, NEW_CLIP_BARS * bar);

	auto edit = edits.begin("Add Clip");
	const auto added = edit.add_midi_clip(track_id, {{}, place.start, 0, place.length, {}});
	edit.commit();
	selection.select_only(added);
	return added;
}

NoteId NoteEditor::add_note(ClipId id, std::int64_t song_tick, std::int64_t length, int pitch)
{
	const auto* clip = project.find_midi_clip(id);

	if (clip == nullptr || song_tick < clip->start || song_tick >= clip->end() || pitch < 0 || pitch > Note::MAX_PITCH)
		return {};

	auto changed = *clip;
	changed.notes.push_back({song_tick - clip->start + clip->offset, std::max(length, MIN_LENGTH), pitch, NEW_VELOCITY});
	changed.number_notes();
	const auto added = changed.notes.back().id;
	sort_by_position(changed.notes);

	++gesture;
	edits.begin("Add Note", gesture_key("note")).set(id, &MidiClip::notes, changed.notes);
	selection.select_notes({{id, added}});
	hold_selected();
	return added;
}

void NoteEditor::begin_gesture()
{
	++gesture;
	hold_selected();
}

void NoteEditor::hold_selected()
{
	held_clip = selection.notes.empty() ? ClipId{} : selection.notes.front().clip;
	held = selected_notes(selection, project);
}

juce::String NoteEditor::gesture_key(const juce::String& name) const
{
	return name + ":" + juce::String(gesture);
}

void NoteEditor::change_held(const juce::String& action_name, const juce::String& merge_key, const std::function<void(Note&)>& change)
{
	const auto* clip = project.find_midi_clip(held_clip);

	if (clip == nullptr)
		return;

	auto notes = clip->notes;

	for (auto& note : notes)
		if (const auto original = std::ranges::find(held, note.id, &Note::id); original != held.end()) {
			note = *original;
			change(note);
		}

	sort_by_position(notes);

	if (notes != clip->notes)
		edits.begin(held.size() == 1 ? action_name : action_name + "s", merge_key).set(held_clip, &MidiClip::notes, notes);
}

void NoteEditor::move_selected(std::int64_t ticks, int semitones)
{
	const auto* clip = project.find_midi_clip(held_clip);

	if (clip == nullptr || held.empty())
		return;

	const auto [lowest, highest] = std::ranges::minmax(held, {}, &Note::pitch);
	const auto first = std::ranges::min(held, {}, &Note::position);
	const auto moved = std::max(ticks, -clip->song_tick(first));
	const auto transposed = std::clamp(semitones, -lowest.pitch, Note::MAX_PITCH - highest.pitch);

	change_held("Move Note", gesture_key("note"), [&](Note& note) {
		note.position += moved;
		note.pitch += transposed;
	});
}

void NoteEditor::move_starts(std::int64_t ticks)
{
	const auto* clip = project.find_midi_clip(held_clip);

	if (clip == nullptr)
		return;

	change_held("Resize Note", gesture_key("note"), [&](Note& note) {
		const auto moved = std::max(std::min(ticks, std::max<std::int64_t>(0, note.length - MIN_LENGTH)), -clip->song_tick(note));
		note.position += moved;
		note.length -= moved;
	});
}

void NoteEditor::move_ends(std::int64_t ticks)
{
	change_held("Resize Note", gesture_key("note"), [&](Note& note) { note.length = std::max(std::min(note.length, MIN_LENGTH), note.length + ticks); });
}

void NoteEditor::change_velocities(float change)
{
	change_held("Note Velocity", gesture_key("velocity"), [&](Note& note) { note.velocity = std::clamp(note.velocity + change, MIN_VELOCITY, 1.0f); });
}

void NoteEditor::begin_velocity_line(ClipId id)
{
	begin_gesture();

	if (held.size() > 1 && held_clip == id)
		return;

	held_clip = id;
	held.clear();

	if (const auto* clip = project.find_midi_clip(id))
		std::ranges::copy_if(clip->notes, std::back_inserter(held), [clip](const Note& note) { return clip->plays(note); });
}

void NoteEditor::draw_velocity_line(const VelocityLine& line)
{
	const auto* clip = project.find_midi_clip(held_clip);

	if (clip == nullptr)
		return;

	change_held("Note Velocity", gesture_key("velocity"), [&](Note& note) {
		if (const auto tick = (double) clip->song_tick(note); !note.is_slide && line.covers(tick))
			note.velocity = std::clamp(line.at(tick), MIN_VELOCITY, 1.0f);
	});
}

void NoteEditor::toggle_slides()
{
	begin_gesture();
	const auto turns_on = !std::ranges::all_of(held, &Note::is_slide);
	change_held(turns_on ? "Make Slide" : "Make Note", {}, [turns_on](Note& note) { note.is_slide = turns_on; });
}

void NoteEditor::set_bend_range(TrackId id, int semitones)
{
	const auto* track = project.find_track(id);
	semitones = std::clamp(semitones, 1, Track::MAX_BEND_RANGE);

	if (track != nullptr && track->bend_range != semitones)
		edits.begin("Bend Range", "bend-range:" + juce::String(id.value)).set(id, &Track::bend_range, semitones);
}

void NoteEditor::nudge_selected(std::int64_t ticks, int semitones)
{
	begin_gesture();

	if (std::ranges::all_of(held, [semitones](const Note& note) { return note.pitch + semitones >= 0 && note.pitch + semitones <= Note::MAX_PITCH; }))
		move_selected(ticks, semitones);
}

void NoteEditor::quantize(ClipId id, std::int64_t grid_step, float strength)
{
	const auto* clip = project.find_midi_clip(id);

	if (clip == nullptr || grid_step <= 0)
		return;

	const auto takes_all = std::ranges::none_of(selection.notes, [id](const ClipNoteId& selected) { return selected.clip == id; });
	auto notes = clip->notes;

	for (auto& note : notes) {
		if (!clip->plays(note) || (!takes_all && !selection.contains(ClipNoteId{id, note.id})))
			continue;

		const auto start = clip->song_tick(note);
		note.position += std::llround((double) (quantized_start(*clip, start, grid_step, project.tempo.signature) - start) * strength);
	}

	sort_by_position(notes);

	if (notes != clip->notes)
		edits.begin("Quantize").set(id, &MidiClip::notes, notes);
}

void NoteEditor::add_copies(const juce::String& action_name, ClipId id, std::vector<Note> copies, std::int64_t ticks)
{
	const auto* clip = project.find_midi_clip(id);

	if (clip == nullptr || copies.empty())
		return;

	auto changed = *clip;

	for (auto& copy : copies) {
		copy.position += ticks;
		copy.id = {};
		changed.notes.push_back(copy);
	}

	changed.number_notes();
	std::vector<ClipNoteId> added;

	for (auto note = changed.notes.end() - (std::ptrdiff_t) copies.size(); note != changed.notes.end(); ++note)
		added.push_back({id, note->id});

	sort_by_position(changed.notes);
	edits.begin(copies.size() == 1 ? action_name : action_name + "s").set(id, &MidiClip::notes, changed.notes);
	selection.select_notes(std::move(added));
}

void NoteEditor::duplicate_selected(std::int64_t grid_step)
{
	const auto copies = selected_notes(selection, project);

	if (copies.empty())
		return;

	const auto start = std::ranges::min(copies, {}, &Note::position).position;
	const auto end = std::ranges::max(copies, {}, &Note::end).end();
	const auto steps = std::max<std::int64_t>(1, (end - start + grid_step / 2) / grid_step);
	add_copies("Duplicate Note", selection.notes.front().clip, copies, steps * grid_step);
}

void NoteEditor::paste(const Clipboard& clipboard, ClipId id, std::int64_t song_tick)
{
	const auto* clip = project.find_midi_clip(id);

	if (clip == nullptr)
		return;

	const auto is_inside = song_tick >= clip->start && song_tick < clip->end();
	add_copies("Paste Note", id, clipboard.notes, (is_inside ? song_tick - clip->start : 0) + clip->offset);
}

void NoteEditor::remove(const ClipNoteId& note)
{
	selection.select_notes({note});
	remove_selected();
}

void NoteEditor::remove_selected()
{
	if (selection.notes.empty())
		return;

	const auto id = selection.notes.front().clip;

	if (const auto* clip = project.find_midi_clip(id)) {
		auto notes = clip->notes;
		std::erase_if(notes, [&](const Note& note) { return selection.contains(ClipNoteId{id, note.id}); });
		edits.begin(selection.notes.size() == 1 ? "Delete Note" : "Delete Notes").set(id, &MidiClip::notes, notes);
	}

	selection.clear_notes();
}
