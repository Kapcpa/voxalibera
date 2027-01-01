#include "core/clipboard.h"
#include "core/editing/clip_editor.h"
#include "core/editing/note_editor.h"
#include "core/editing/track_editor.h"
#include "core/saving/project_file.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
	constexpr std::int64_t BEAT = TICKS_PER_BEAT;
	constexpr std::int64_t BAR = 4 * BEAT;
	constexpr int C4 = 60;
	constexpr int E4 = 64;

	struct Roll
	{
		Project project;
		EditHistory edits{project};
		Selection selection;
		Clipboard clipboard;
		TrackEditor tracks{project, edits, selection};
		ClipEditor clips{project, edits, selection};
		NoteEditor notes{project, edits, selection};
		TrackId keys = tracks.add({"Keys", TrackChannels::stereo, {}, TrackKind::instrument});
		ClipId clip = notes.add_clip(keys, BAR + 100);

		const MidiClip& shown() const { return *project.find_midi_clip(clip); }
		const Note& at(NoteId id) const { return *shown().find_note(id); }
		void select(std::vector<NoteId> ids)
		{
			std::vector<ClipNoteId> selected;

			for (const auto id : ids)
				selected.push_back({clip, id});

			selection.select_notes(selected);
		}
	};
}

TEST_CASE("a new clip starts at the playhead's bar and fits between others")
{
	Roll roll;
	CHECK(roll.shown().start == BAR);
	CHECK(roll.shown().length == 4 * BAR);

	const auto after = roll.notes.add_clip(roll.keys, 2 * BAR);
	CHECK(roll.project.find_midi_clip(after)->start == 5 * BAR);

	const auto before = roll.notes.add_clip(roll.keys, 0);
	CHECK(roll.project.find_midi_clip(before)->start == 0);
	CHECK(roll.project.find_midi_clip(before)->length == BAR);

	const auto guitar = roll.tracks.add({"Guitar", TrackChannels::mono, {}});
	CHECK(!roll.notes.add_clip(guitar, 0).is_valid());
}

TEST_CASE("drawing a note and stretching it is one undo step")
{
	Roll roll;
	const auto added = roll.notes.add_note(roll.clip, BAR + BEAT, BEAT, C4);
	roll.notes.move_ends(BEAT);
	roll.notes.move_ends(2 * BEAT);
	CHECK(roll.at(added).position == BEAT);
	CHECK(roll.at(added).length == 3 * BEAT);
	CHECK(roll.selection.contains(ClipNoteId{roll.clip, added}));

	roll.edits.undo();
	roll.selection.forget_missing(roll.project);
	CHECK(roll.shown().notes.empty());
	CHECK(roll.selection.notes.empty());
}

TEST_CASE("notes are only drawn inside the clip")
{
	Roll roll;
	CHECK(!roll.notes.add_note(roll.clip, 0, BEAT, C4).is_valid());
	CHECK(!roll.notes.add_note(roll.clip, 5 * BAR, BEAT, C4).is_valid());
	CHECK(!roll.notes.add_note(roll.clip, BAR, BEAT, Note::MAX_PITCH + 1).is_valid());
}

TEST_CASE("notes of a trimmed clip land where they were drawn")
{
	Roll roll;
	roll.clips.set_midi_start(roll.clip, 2 * BAR);
	const auto hidden_side = roll.notes.add_note(roll.clip, 2 * BAR, BEAT, C4);
	CHECK(roll.at(hidden_side).position == BAR);
	CHECK(roll.shown().song_tick(roll.at(hidden_side)) == 2 * BAR);

	roll.clips.set_midi_start(roll.clip, 0);
	const auto early = roll.notes.add_note(roll.clip, 0, BEAT, C4);
	CHECK(roll.at(early).position == -BAR);

	const auto loaded = read_project(write_project(roll.project, "test"))->project;
	CHECK(loaded.tracks.front().midi_clips.front().notes.size() == 2);
	CHECK(loaded.tracks.front().midi_clips.front().notes.front().position == -BAR);
}

TEST_CASE("selected notes move together and stop at the edges")
{
	Roll roll;
	const auto low = roll.notes.add_note(roll.clip, BAR, BEAT, 2);
	const auto high = roll.notes.add_note(roll.clip, BAR + BEAT, BEAT, E4);
	roll.select({low, high});
	roll.notes.begin_gesture();
	roll.notes.move_selected(-100 * BAR, -10);
	CHECK(roll.shown().song_tick(roll.at(low)) == 0);
	CHECK(roll.shown().song_tick(roll.at(high)) == BEAT);
	CHECK(roll.at(low).pitch == 0);
	CHECK(roll.at(high).pitch == E4 - 2);

	roll.notes.move_selected(BEAT, 1);
	CHECK(roll.at(low).position == BEAT);
	CHECK(roll.at(high).pitch == E4 + 1);

	roll.edits.undo();
	CHECK(roll.at(low).position == 0);
	CHECK(roll.at(low).pitch == 2);
}

TEST_CASE("resizing keeps the other edge and a shortest length")
{
	Roll roll;
	const auto note = roll.notes.add_note(roll.clip, BAR + BEAT, 2 * BEAT, C4);
	roll.notes.begin_gesture();
	roll.notes.move_starts(BEAT);
	CHECK(roll.at(note).position == 2 * BEAT);
	CHECK(roll.at(note).end() == 3 * BEAT);
	roll.notes.move_starts(100 * BEAT);
	CHECK(roll.at(note).length == NoteEditor::MIN_LENGTH);
	CHECK(roll.at(note).end() == 3 * BEAT);

	roll.notes.begin_gesture();
	roll.notes.move_ends(-100 * BEAT);
	CHECK(roll.at(note).length == NoteEditor::MIN_LENGTH);
}

TEST_CASE("velocity changes keep differences until the limit and come back")
{
	Roll roll;
	const auto first = roll.notes.add_note(roll.clip, BAR, BEAT, C4);
	const auto second = roll.notes.add_note(roll.clip, BAR + BEAT, BEAT, C4);
	roll.select({second});
	roll.notes.begin_gesture();
	roll.notes.change_velocities(-0.3f);
	roll.select({first, second});
	roll.notes.begin_gesture();
	roll.notes.change_velocities(1.0f);
	CHECK(juce::exactlyEqual(roll.at(first).velocity, roll.at(second).velocity));
	roll.notes.change_velocities(0.0f);
	CHECK(roll.at(first).velocity > roll.at(second).velocity);
	roll.notes.change_velocities(-5.0f);
	CHECK(roll.at(first).velocity > 0.0f);
}

TEST_CASE("copies of notes get their own ids and the selection")
{
	Roll roll;
	const auto note = roll.notes.add_note(roll.clip, BAR, BEAT - 40, C4);
	roll.notes.duplicate_selected(BEAT / 4);
	REQUIRE(roll.shown().notes.size() == 2);
	CHECK(roll.shown().notes[1].position == BEAT);
	CHECK(roll.shown().notes[1].id != note);
	CHECK(roll.selection.notes == std::vector<ClipNoteId>{{roll.clip, roll.shown().notes[1].id}});

	roll.clipboard.copy_notes(roll.selection, roll.project);
	roll.notes.paste(roll.clipboard, roll.clip, 2 * BAR);
	REQUIRE(roll.shown().notes.size() == 3);
	CHECK(roll.shown().notes[2].position == BAR);

	roll.notes.paste(roll.clipboard, roll.clip, 100 * BAR);
	REQUIRE(roll.shown().notes.size() == 4);
	CHECK(roll.shown().notes[1].position == 0);

	roll.selection.select_only(roll.clip);
	roll.clipboard.copy(roll.selection, roll.project, 48000.0);
	CHECK(roll.clipboard.notes.empty());
}

TEST_CASE("deleting selected notes leaves the clip and the others")
{
	Roll roll;
	const auto kept = roll.notes.add_note(roll.clip, BAR, BEAT, C4);
	roll.notes.add_note(roll.clip, BAR, BEAT, E4);
	roll.notes.remove_selected();
	REQUIRE(roll.shown().notes.size() == 1);
	CHECK(roll.shown().notes[0].id == kept);
	CHECK(roll.selection.contains(roll.clip));
	roll.edits.undo();
	CHECK(roll.shown().notes.size() == 2);
}

TEST_CASE("quantize moves starts by its strength and keeps lengths")
{
	Roll roll;
	const auto early = roll.notes.add_note(roll.clip, BAR + BEAT - 40, 500, C4);
	const auto late = roll.notes.add_note(roll.clip, BAR + 2 * BEAT + 60, 500, E4);
	roll.notes.quantize(roll.clip, BEAT / 4, 0.5f);
	CHECK(roll.at(late).position == 2 * BEAT + 30);
	CHECK(roll.at(early).position == BEAT - 40);

	roll.selection.clear_notes();
	roll.notes.quantize(roll.clip, BEAT / 4, 1.0f);
	CHECK(roll.at(early).position == BEAT);
	CHECK(roll.at(late).position == 2 * BEAT);
	CHECK(roll.at(late).length == 500);

	roll.edits.undo();
	CHECK(roll.at(early).position == BEAT - 40);
}

TEST_CASE("quantize keeps playing notes in the clip and leaves hidden ones")
{
	Roll roll;
	const auto hidden = roll.notes.add_note(roll.clip, BAR + 50, BEAT, C4);
	const auto first = roll.notes.add_note(roll.clip, BAR + BEAT + 110, BEAT, C4);
	const auto last = roll.notes.add_note(roll.clip, 5 * BAR - 10, BEAT, C4);
	roll.clips.set_midi_start(roll.clip, BAR + BEAT + 100);
	roll.selection.clear_notes();
	roll.notes.quantize(roll.clip, BEAT / 4, 1.0f);
	CHECK(roll.at(hidden).position == 50);
	CHECK(roll.shown().song_tick(roll.at(first)) == BAR + BEAT + 100);
	CHECK(roll.shown().song_tick(roll.at(last)) == 5 * BAR - BEAT / 4);
}

TEST_CASE("an octave past the last key moves nothing")
{
	Roll roll;
	const auto note = roll.notes.add_note(roll.clip, BAR, BEAT, 120);
	roll.notes.nudge_selected(0, 12);
	CHECK(roll.at(note).pitch == 120);
	roll.notes.nudge_selected(0, -12);
	CHECK(roll.at(note).pitch == 108);
}

TEST_CASE("velocities painted in one drag are one undo step and leave other notes")
{
	Roll roll;
	const auto first = roll.notes.add_note(roll.clip, BAR, BEAT, C4);
	const auto second = roll.notes.add_note(roll.clip, BAR + BEAT, BEAT, C4);
	const auto third = roll.notes.add_note(roll.clip, BAR + 2 * BEAT, BEAT, C4);
	roll.notes.begin_velocities(roll.clip);
	roll.notes.set_velocities({{first, 0.9f}});
	roll.notes.set_velocities({{first, 0.7f}, {second, -1.0f}});
	CHECK(roll.at(first).velocity == Catch::Approx(0.7f));
	CHECK(roll.at(second).velocity == Catch::Approx(NoteEditor::MIN_VELOCITY));
	CHECK(roll.at(third).velocity == Catch::Approx(NoteEditor::NEW_VELOCITY));

	roll.edits.undo();
	CHECK(roll.at(first).velocity == Catch::Approx(NoteEditor::NEW_VELOCITY));
	CHECK(roll.at(second).velocity == Catch::Approx(NoteEditor::NEW_VELOCITY));
}
