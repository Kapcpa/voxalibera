#include "core/audio/note_events.h"
#include "core/clipboard.h"
#include "core/editing/clip_editor.h"
#include "core/editing/track_editor.h"
#include "core/project/takes.h"
#include "core/saving/project_file.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

namespace
{
	constexpr double RATE = 48000.0;
	constexpr std::int64_t BEAT = TICKS_PER_BEAT;
	constexpr std::int64_t BAR = 4 * BEAT;
	constexpr int FIRST = 60;
	constexpr int SECOND = 72;

	struct Fixture
	{
		Fixture()
		{
			project.sample_rate = RATE;
			track = tracks.add({"Keys", TrackChannels::stereo, {}, TrackKind::instrument});
		}

		ClipId record(int pitch, bool active = true)
		{
			MidiClip clip;
			clip.length = BAR;
			clip.active = active;

			for (int beat = 0; beat < 4; ++beat) {
				Note note;
				note.position = beat * BEAT;
				note.length = BEAT / 2;
				note.pitch = pitch;
				clip.notes.push_back(note);
			}

			auto edit = edits.begin("Record");
			return add_take(edit, project, track, clip);
		}

		std::vector<int> heard() const
		{
			std::vector<int> pitches;

			for (const auto& event : note_events(keys().midi_clips, project.tempo, RATE))
				pitches.push_back(event.pitch);

			return pitches;
		}

		const Track& keys() const { return *project.find_track(track); }

		Project project;
		EditHistory edits{project};
		Selection selection;
		TrackEditor tracks{project, edits, selection};
		ClipEditor clips{project, edits, selection};
		Clipboard clipboard;
		TrackId track;
	};
}

TEST_CASE("the last MIDI take plays and a range can come from another one")
{
	Fixture fixture;
	fixture.record(FIRST);
	fixture.record(SECOND);
	CHECK(lane_count(fixture.keys()) == 2);
	CHECK(fixture.heard() == std::vector{SECOND, SECOND, SECOND, SECOND});

	fixture.clips.comp(fixture.track, 0, BEAT, 3 * BEAT);
	CHECK(fixture.heard() == std::vector{SECOND, FIRST, FIRST, SECOND});

	fixture.edits.undo();
	CHECK(fixture.heard() == std::vector{SECOND, SECOND, SECOND, SECOND});
}

TEST_CASE("an unfinished pass is kept on its lane without playing")
{
	Fixture fixture;
	fixture.record(FIRST);
	const auto unfinished = fixture.record(SECOND, false);
	CHECK(fixture.project.find_midi_clip(unfinished)->lane == 1);
	CHECK(fixture.heard() == std::vector{FIRST, FIRST, FIRST, FIRST});

	fixture.clips.choose_take(unfinished);
	CHECK(fixture.heard() == std::vector{SECOND, SECOND, SECOND, SECOND});
}

TEST_CASE("keeping the comp leaves one lane of MIDI clips")
{
	Fixture fixture;
	fixture.record(FIRST);
	fixture.record(SECOND);
	fixture.clips.comp(fixture.track, 0, 0, BEAT);
	fixture.clips.keep_comp(fixture.track);
	CHECK(!has_takes(fixture.keys()));
	CHECK(fixture.keys().midi_clips.size() == 2);
	CHECK(fixture.heard() == std::vector{FIRST, SECOND, SECOND, SECOND});
}

TEST_CASE("copying and deleting a MIDI comp takes every lane under it")
{
	Fixture fixture;
	fixture.record(FIRST);
	const auto second = fixture.record(SECOND);
	fixture.clips.comp(fixture.track, 0, 0, 2 * BEAT);
	fixture.selection.select_only(second);

	for (const auto& clip : fixture.keys().midi_clips)
		if (clip.active && !fixture.selection.contains(clip.id))
			fixture.selection.toggle(clip.id);

	fixture.clips.duplicate_selected(RATE);
	CHECK(lane_count(fixture.keys()) == 2);
	CHECK(fixture.heard() == std::vector{FIRST, FIRST, SECOND, SECOND, FIRST, FIRST, SECOND, SECOND});

	fixture.clips.remove_selected();
	CHECK(fixture.heard() == std::vector{FIRST, FIRST, SECOND, SECOND});
	CHECK(fixture.keys().midi_clips.size() == 4);
}

TEST_CASE("MIDI takes are saved with their lanes")
{
	Fixture fixture;
	fixture.record(FIRST);
	fixture.record(SECOND);
	const auto loaded = read_project(write_project(fixture.project, "test"))->project;
	const auto& clips = loaded.tracks.front().midi_clips;
	REQUIRE(clips.size() == 2);
	CHECK(lane_count(loaded.tracks.front()) == 2);
	CHECK(std::ranges::count(clips, true, &MidiClip::active) == 1);
}
