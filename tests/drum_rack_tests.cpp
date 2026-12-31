#include "core/editors.h"
#include "core/project/project_file.h"

#include <catch2/catch_test_macros.hpp>

namespace
{
	struct Beat
	{
		Beat()
		{
			Track track;
			track.kind = TrackKind::drum_rack;
			track.name = "Drums";
			track.channels = TrackChannels::stereo;
			track.input = {TrackInput::NONE};
			rack = edits.begin("Add").add_track(track, 0);
			kick = edits.begin("Add").add_sound(rack, sound("Kick", 36), 0);
			hat = edits.begin("Add").add_sound(rack, sound("Hat", 42), 1);

			Pattern pattern;
			pattern.name = "A";
			pattern.length = 4 * TICKS_PER_BEAT;
			pattern.swing = 0.5625f;
			pattern.notes = {{0, 240, 36, 1.0f}, {240, 240, 42, 0.5f, 2.0f, -0.25f, -0.5f}};
			verse = edits.begin("Add").add_pattern(rack, pattern, 0);
			clip = edits.begin("Add").add_pattern_clip(rack, {{}, verse, 3840, 960, 7680});
		}

		static Track sound(const juce::String& name, int pitch)
		{
			Track track;
			track.name = name;
			track.channels = TrackChannels::stereo;
			track.input = {TrackInput::NONE};
			track.sample = {"audio/" + name + ".wav", pitch, -3.0f, 0.75f, 1};
			return track;
		}

		const Track& drums() const { return *project.find_track(rack); }

		Project project;
		EditHistory edits{project};
		Selection selection;
		TrackEditor tracks{project, edits, selection};
		TrackId rack;
		TrackId kick;
		TrackId hat;
		PatternId verse;
		ClipId clip;
	};
}

TEST_CASE("a drum rack survives writing and reading back")
{
	Beat beat;
	const auto bus = beat.edits.begin("Add").add_bus({});
	beat.tracks.add_send({beat.hat}, bus);

	const auto loaded = read_project(write_project(beat.project, "test"));
	REQUIRE(loaded);
	CHECK(loaded->problems.isEmpty());
	REQUIRE(loaded->project.tracks.size() == 1);

	const auto& rack = loaded->project.tracks[0];
	CHECK(rack.kind == TrackKind::drum_rack);
	REQUIRE(rack.sounds.size() == 2);
	CHECK(rack.sounds[1].name == "Hat");
	CHECK(rack.sounds[1].sample == beat.drums().sounds[1].sample);
	CHECK(rack.sounds[1].output == rack.id);
	CHECK(rack.sounds[1].sends == beat.drums().sounds[1].sends);
	REQUIRE(rack.patterns.size() == 1);
	CHECK(rack.patterns[0].name == "A");
	CHECK(rack.patterns[0].length == 4 * TICKS_PER_BEAT);
	CHECK(rack.patterns[0].notes == beat.drums().patterns[0].notes);
	REQUIRE(rack.pattern_clips.size() == 1);
	CHECK(rack.pattern_clips[0].pattern == beat.verse);
	CHECK(rack.pattern_clips[0].start == 3840);
	CHECK(rack.pattern_clips[0].offset == 960);
	CHECK(rack.pattern_clips[0].length == 7680);
	CHECK(loaded->project.next_id == beat.project.next_id);
	CHECK(sample_files(loaded->project) == juce::StringArray{"audio/Kick.wav", "audio/Hat.wav"});
}

TEST_CASE("sounds and patterns can be removed and come back with undo")
{
	Beat beat;

	beat.selection.select_only(beat.kick);
	beat.tracks.remove_selected();
	REQUIRE(beat.drums().sounds.size() == 1);
	CHECK(beat.drums().sounds[0].id == beat.hat);
	beat.edits.undo();
	REQUIRE(beat.drums().sounds.size() == 2);
	CHECK(beat.drums().sounds[0].id == beat.kick);

	beat.edits.begin("Remove").remove_pattern(beat.verse);
	CHECK(beat.drums().patterns.empty());
	CHECK(beat.drums().pattern_clips.empty());
	beat.edits.undo();
	CHECK(beat.drums().patterns.size() == 1);
	CHECK(beat.project.find_pattern_clip(beat.clip) != nullptr);

	beat.edits.begin("Remove").remove_track(beat.rack);
	CHECK(beat.project.find_track(beat.kick) == nullptr);
	beat.edits.undo();
	CHECK(beat.project.find_rack_of(beat.kick)->id == beat.rack);
}

TEST_CASE("sounds and patterns only go into a drum rack")
{
	Beat beat;
	const auto guitar = beat.edits.begin("Add").add_track({}, 1);

	CHECK_FALSE(beat.edits.begin("Add").add_sound(guitar, {}, 0).is_valid());
	CHECK_FALSE(beat.edits.begin("Add").add_pattern(guitar, {}, 0).is_valid());
	CHECK_FALSE(beat.edits.begin("Add").add_pattern_clip(guitar, {{}, beat.verse, 0, 0, 960}).is_valid());
}

TEST_CASE("a damaged drum rack keeps what can be read")
{
	const auto loaded = read_project(R"({
		"tracks": [{"id": 1, "kind": "drum-rack",
			"sounds": [{"id": 2, "output": 99}, {"id": 2}],
			"patterns": [{"id": 3, "length": 960, "swing": 9, "notes": [{"position": 0, "pitch": 36}, {"position": 960, "pitch": 36}, {"position": 0, "pitch": 500}]}, {"id": 4}],
			"pattern-clips": [{"id": 5, "pattern": 3, "length": 960}, {"id": 6, "pattern": 4, "length": 960}]}]
	})");

	REQUIRE(loaded);
	CHECK(loaded->problems.size() == 3);

	const auto& rack = loaded->project.tracks[0];
	REQUIRE(rack.sounds.size() == 1);
	CHECK(rack.sounds[0].output == rack.id);
	REQUIRE(rack.patterns.size() == 1);
	CHECK_FALSE(rack.patterns[0].swing > Pattern::MAX_SWING);
	CHECK(rack.patterns[0].notes.size() == 1);
	CHECK(rack.pattern_clips.size() == 1);
}
