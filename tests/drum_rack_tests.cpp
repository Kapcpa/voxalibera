#include "core/audio/drum_events.h"
#include "core/clipboard.h"
#include "core/drum_rack/clip_notes.h"
#include "core/drum_rack/drum_rack_editor.h"
#include "core/drum_rack/pattern_editor.h"
#include "core/drum_rack/step_editor.h"
#include "core/editing/clip_editor.h"
#include "core/editing/route_editor.h"
#include "core/editing/track_editor.h"
#include "core/project/routing.h"
#include "core/saving/project_file.h"
#include "engine/playback/mix_renderer.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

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

		const Track& drum_track() const { return *project.find_track(rack); }

		Project project;
		EditHistory edits{project};
		Selection selection;
		TrackEditor tracks{project, edits, selection};
		RouteEditor routes{project, edits, selection};
		ClipEditor clips{project, edits, selection};
		PatternEditor patterns{project, edits, selection};
		StepEditor steps{project, edits, selection};
		Clipboard clipboard;
		DrumRackEditor drums{project, edits, tracks};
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
	beat.routes.add_send({beat.hat}, bus);

	const auto loaded = read_project(write_project(beat.project, "test"));
	REQUIRE(loaded);
	CHECK(loaded->problems.isEmpty());
	REQUIRE(loaded->project.tracks.size() == 1);

	const auto& rack = loaded->project.tracks[0];
	CHECK(rack.kind == TrackKind::drum_rack);
	REQUIRE(rack.sounds.size() == 2);
	CHECK(rack.sounds[1].name == "Hat");
	CHECK(rack.sounds[1].sample == beat.drum_track().sounds[1].sample);
	CHECK(rack.sounds[1].output == rack.id);
	CHECK(rack.sounds[1].sends == beat.drum_track().sounds[1].sends);
	REQUIRE(rack.patterns.size() == 1);
	CHECK(rack.patterns[0].name == "A");
	CHECK(rack.patterns[0].length == 4 * TICKS_PER_BEAT);
	CHECK(rack.patterns[0].notes == beat.drum_track().patterns[0].notes);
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
	REQUIRE(beat.drum_track().sounds.size() == 1);
	CHECK(beat.drum_track().sounds[0].id == beat.hat);
	beat.edits.undo();
	REQUIRE(beat.drum_track().sounds.size() == 2);
	CHECK(beat.drum_track().sounds[0].id == beat.kick);

	beat.edits.begin("Remove").remove_pattern(beat.verse);
	CHECK(beat.drum_track().patterns.empty());
	CHECK(beat.drum_track().pattern_clips.empty());
	beat.edits.undo();
	CHECK(beat.drum_track().patterns.size() == 1);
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
	CHECK(rack.patterns[0].notes.size() == 2);
	CHECK(rack.pattern_clips.size() == 1);
}

namespace
{
	constexpr double RATE = 48000.0;
	constexpr std::int64_t STEP_SAMPLES = 6000;

	std::vector<std::int64_t> hit_positions(const std::vector<DrumEvent>& events)
	{
		std::vector<std::int64_t> positions;

		for (const auto& event : events)
			if (event.is_hit)
				positions.push_back(event.position);

		return positions;
	}

	std::shared_ptr<DrumVoices> voices_of_constant(int length)
	{
		juce::AudioBuffer<float> audio(1, length);

		for (int sample = 0; sample < length; ++sample)
			audio.setSample(0, sample, 1.0f);

		return std::make_shared<DrumVoices>(std::make_shared<const SampleData>(audio, RATE), std::make_shared<const PitchKernels>(ResamplingKernel::REALTIME_TAPS));
	}

	std::vector<float> render_drums(const EngineSnapshot& snapshot, const std::vector<Transport::Block>& blocks)
	{
		MixRenderer renderer;
		std::vector<float> mix;

		for (const auto& block : blocks) {
			std::vector<float> left((size_t) block.length), right((size_t) block.length);
			float* outputs[]{left.data(), right.data()};
			renderer.render(snapshot, {}, outputs, 2, block.length, block);
			mix.insert(mix.end(), left.begin(), left.end());
		}

		return mix;
	}

	EngineSnapshot snapshot_of(std::shared_ptr<DrumVoices> voices, std::vector<DrumEvent> events)
	{
		TrackPlayback track;
		track.channels = 2;
		track.drum_voices = std::move(voices);
		track.drum_events = std::move(events);

		EngineSnapshot snapshot;
		snapshot.tracks.push_back(std::move(track));
		return snapshot;
	}

	bool near(float value, float expected)
	{
		return std::abs(value - expected) < 0.001f;
	}
}

TEST_CASE("swing moves only every second sixteenth")
{
	CHECK(swung_position(0, 0.75f) == 0);
	CHECK(swung_position(240, 0.75f) == 360);
	CHECK(swung_position(480, 0.75f) == 480);
	CHECK(swung_position(720, 0.5f) == 720);
	CHECK(swung_position(720, 0.75f) == 840);
}

TEST_CASE("a pattern repeats along its clip, from the clip's offset")
{
	Beat beat;
	const auto& rack = beat.drum_track();
	const auto events = drum_events(rack, rack.sounds[0], {}, RATE, RATE);
	const auto first_bar = 16 * STEP_SAMPLES;

	CHECK(hit_positions(events) == std::vector<std::int64_t>{first_bar + 12 * STEP_SAMPLES, first_bar + 28 * STEP_SAMPLES});
	CHECK(hit_positions(drum_events(rack, rack.sounds[0], {60.0, {}}, RATE, RATE)).front() == 2 * (first_bar + 12 * STEP_SAMPLES));
	CHECK(events.size() == 4);
	CHECK_FALSE(events[1].is_hit);
}

TEST_CASE("a hit rings past the loop end and is cut when playback stops")
{
	const auto snapshot = snapshot_of(voices_of_constant(1000), {{900, true}});
	const Transport::Loop loop{true, 0, 1000};
	const auto mix = render_drums(snapshot, {
												{.playing = true, .start = 800, .length = 200, .loop = loop},
												{.playing = true, .start = 0, .length = 300, .loop = loop},
												{.playing = false, .start = 300, .length = 300},
											});

	CHECK(near(mix[99], 0.0f));
	CHECK(near(mix[100], 1.0f));
	CHECK(near(mix[499], 1.0f));
	CHECK(near(mix[500 + DrumVoices::CUT_SAMPLES / 2], 0.5f));
	CHECK(near(mix[500 + DrumVoices::CUT_SAMPLES], 0.0f));
	CHECK(near(mix[799], 0.0f));
}

TEST_CASE("an export lets the last hit ring after the end")
{
	auto snapshot = snapshot_of(voices_of_constant(1000), {{0, true}});
	snapshot.drums_ring_after_stop = true;
	const auto mix = render_drums(snapshot, {{.playing = true, .start = 0, .length = 200}, {.playing = false, .start = 200, .length = 900}});
	CHECK(near(mix[900], 1.0f));
	CHECK(near(mix[1000], 0.0f));
}

TEST_CASE("a new hit or a choke cuts the ringing one, the same in any block size")
{
	const std::vector<DrumEvent> events{{10, true}, {500, true, 0.7}, {900, false}};
	const auto whole = render_drums(snapshot_of(voices_of_constant(5000), events), {{.playing = true, .start = 0, .length = 2000}});
	std::vector<Transport::Block> blocks;

	for (int start = 0; start < 2000; start += 100)
		blocks.push_back({.playing = true, .start = start, .length = 100});

	const auto split = render_drums(snapshot_of(voices_of_constant(5000), events), blocks);

	for (size_t sample = 0; sample < whole.size(); ++sample)
		if (!near(whole[sample], split[sample]))
			FAIL("different at " << sample);

	CHECK(near(whole[400], 1.0f));
	CHECK(near(whole[500 + DrumVoices::CUT_SAMPLES], 1.0f));
	CHECK(near(whole[900 + DrumVoices::CUT_SAMPLES], 0.0f));
}

TEST_CASE("solo on a sound or on its rack is heard through the rack")
{
	Beat beat;
	CHECK(sources_in_order(beat.project).size() == 2);
	CHECK(buses_in_order(beat.project).front()->id == beat.rack);

	beat.tracks.toggle(beat.kick, &Track::solo, "Solo");
	CHECK(SoloRouting(beat.project).is_heard(beat.kick, beat.rack));
	CHECK(SoloRouting(beat.project).is_heard(beat.rack, MASTER_TRACK));
	CHECK_FALSE(SoloRouting(beat.project).is_heard(beat.hat, beat.rack));

	beat.edits.undo();
	beat.tracks.toggle(beat.rack, &Track::solo, "Solo");
	CHECK(SoloRouting(beat.project).is_heard(beat.hat, beat.rack));
}

TEST_CASE("a new rack starts with pattern A on the timeline and goes away with one undo")
{
	Beat beat;
	const auto id = beat.drums.add_rack("", 5 * TICKS_PER_BEAT);
	const auto& rack = *beat.project.find_track(id);

	CHECK(rack.kind == TrackKind::drum_rack);
	CHECK(rack.name == "Drums 2");
	REQUIRE(rack.patterns.size() == 1);
	CHECK(rack.patterns[0].name == "A");
	REQUIRE(rack.pattern_clips.size() == 1);
	CHECK(rack.pattern_clips[0].pattern == rack.patterns[0].id);
	CHECK(rack.pattern_clips[0].start == 4 * TICKS_PER_BEAT);

	beat.edits.undo();
	CHECK(beat.project.find_track(id) == nullptr);
}

TEST_CASE("new sounds get their own notes")
{
	Beat beat;
	auto edit = beat.edits.begin("Add Sounds");
	const auto first = beat.drums.add_sound(edit, beat.rack, "Snare", "audio/snare.wav");
	const auto second = beat.drums.add_sound(edit, beat.rack, "Clap", "audio/clap.wav");
	edit.commit();

	CHECK(beat.project.find_track(first)->sample.pitch == 37);
	CHECK(beat.project.find_track(second)->sample.pitch == 38);
	CHECK(beat.project.find_track(second)->output == beat.rack);
}

TEST_CASE("racks and sounds can't be armed, moved to a bus or given audio clips")
{
	Beat beat;
	const auto guitar = beat.tracks.add({"Guitar", TrackChannels::mono, {}});
	const auto clip = beat.edits.begin("Add").add_clip(guitar, {{}, "audio/guitar.wav", 0, 0, 1000, 1000});

	beat.selection.tracks = {beat.rack, beat.kick, guitar};
	beat.tracks.toggle_selected(&Track::armed, "Arm Track");
	CHECK_FALSE(beat.project.find_track(beat.rack)->armed);
	CHECK_FALSE(beat.project.find_track(beat.kick)->armed);
	CHECK(beat.project.find_track(guitar)->armed);

	beat.routes.set_output({beat.kick}, MASTER_TRACK);
	beat.routes.set_output_to_new_bus({beat.kick});
	CHECK(beat.project.find_track(beat.kick)->output == beat.rack);
	CHECK(beat.project.buses.empty());

	beat.selection.select_only(clip);
	const auto towards_rack = beat.project.index_of(beat.rack) - beat.project.index_of(guitar);
	CHECK(beat.clips.limit_move({100, towards_rack}, RATE).track_offset == 0);
}

TEST_CASE("a sound can be auditioned while the transport is stopped")
{
	auto snapshot = snapshot_of(voices_of_constant(1000), {});
	snapshot.tracks[0].sound = 7;
	snapshot.tracks[0].audition = {0, true};

	MixRenderer renderer;
	std::vector<float> left(500), right(500);
	float* outputs[]{left.data(), right.data()};
	renderer.auditions.push(3);
	renderer.render(snapshot, {}, outputs, 2, 500, {.playing = false});
	CHECK(near(left[250], 0.0f));

	renderer.auditions.push(7);
	renderer.render(snapshot, {}, outputs, 2, 500, {.playing = false});
	CHECK(near(left[250], 1.0f));
	renderer.render(snapshot, {}, outputs, 2, 500, {.playing = false});
	CHECK(near(left[250], 1.0f));
}

TEST_CASE("splitting a pattern clip keeps every hit where it was")
{
	Beat beat;
	const auto before = hit_positions(drum_events(beat.drum_track(), beat.drum_track().sounds[0], {}, RATE, RATE));
	beat.selection.select_only(beat.clip);
	beat.clips.split_selected(ticks_to_samples(3840 + 4000, {}, RATE), RATE);

	REQUIRE(beat.drum_track().pattern_clips.size() == 2);
	CHECK(beat.drum_track().pattern_clips[1].start == 3840 + 4000);
	CHECK(beat.drum_track().pattern_clips[1].offset == (960 + 4000) % 3840);
	CHECK(hit_positions(drum_events(beat.drum_track(), beat.drum_track().sounds[0], {}, RATE, RATE)) == before);
}

TEST_CASE("the edges of a pattern clip only trim it")
{
	Beat beat;
	beat.patterns.set_clip_end(beat.clip, 100 * 3840);

	const auto& clip = *beat.project.find_pattern_clip(beat.clip);
	CHECK(clip.length == 3840 - 960);

	beat.patterns.set_clip_start(beat.clip, 0);
	CHECK(clip.start == 3840 - 960);
	CHECK(clip.offset == 0);
	CHECK(clip.length == 3840);

	beat.patterns.set_clip_start(beat.clip, 3840);
	CHECK(clip.offset == 960);

	beat.patterns.set_clip_end(beat.clip, -100);
	CHECK(clip.length == PatternEditor::MIN_CLIP_LENGTH);
}

TEST_CASE("pattern clips move, copy and get deleted together with audio clips")
{
	Beat beat;
	const auto guitar = beat.tracks.add({"Guitar", TrackChannels::mono, {}});
	const auto audio = beat.edits.begin("Add").add_clip(guitar, {{}, "audio/guitar.wav", 48000, 0, 24000, 24000});
	beat.selection.clips = {audio, beat.clip};

	beat.clips.move_selected({24000, 1}, RATE);
	CHECK(beat.project.find_clip(audio)->start == 72000);
	CHECK(beat.project.find_track_of(audio)->id == guitar);
	CHECK(beat.project.find_pattern_clip(beat.clip)->start == 3840 + 960);

	CHECK(beat.clips.limit_move({-1000000, 0}, RATE).delta == -72000);

	beat.clips.duplicate_selected(RATE);
	REQUIRE(beat.drum_track().pattern_clips.size() == 2);
	CHECK(beat.drum_track().pattern_clips[1].start - (3840 + 960) == samples_to_ticks(120000 + 192000 - 72000, {}, RATE));
	CHECK(beat.selection.clips.size() == 2);

	beat.clipboard.copy(beat.selection, beat.project, RATE);
	beat.clips.remove_selected();
	CHECK(beat.drum_track().pattern_clips.size() == 1);
	CHECK(beat.selection.clips.empty());

	beat.clips.paste_clips(beat.clipboard, 0, RATE);
	CHECK(beat.drum_track().pattern_clips.size() == 2);
	CHECK(beat.project.find_track(guitar)->clips.size() == 2);

	beat.edits.undo();
	beat.edits.undo();
	beat.edits.undo();
	beat.edits.undo();
	CHECK(beat.drum_track().pattern_clips.size() == 1);
	CHECK(beat.project.find_pattern_clip(beat.clip)->start == 3840);
}

TEST_CASE("choosing or adding a pattern changes the selected clips")
{
	Beat beat;
	const auto unused = beat.patterns.add_pattern(beat.rack, beat.verse);
	CHECK(beat.project.find_pattern(unused)->name == "B");
	CHECK(beat.project.find_pattern(unused)->notes == beat.project.find_pattern(beat.verse)->notes);
	CHECK(beat.project.find_pattern_clip(beat.clip)->pattern == beat.verse);

	beat.selection.select_only(beat.clip);
	const auto copy = beat.patterns.add_pattern(beat.rack, beat.verse);
	CHECK(beat.project.find_pattern(copy)->name == "C");
	CHECK(beat.project.find_pattern_clip(beat.clip)->pattern == copy);

	beat.edits.begin("Clear").set(copy, &Pattern::notes, std::vector<Note>{});
	CHECK(beat.project.find_pattern(beat.verse)->notes.size() == 2);

	beat.patterns.use_pattern(beat.verse);
	CHECK(beat.project.find_pattern_clip(beat.clip)->pattern == beat.verse);
}

TEST_CASE("adding a pattern to the track again puts it after the last one")
{
	Beat beat;
	const auto added_start = [&](std::int64_t tick) {
		beat.patterns.add_to_track(beat.verse, tick);
		const auto& added = beat.drum_track().pattern_clips.back();
		CHECK(added.length == 3840);
		CHECK(beat.selection.clips.empty());
		return added.start;
	};

	CHECK(added_start(100) == 0);
	CHECK(added_start(100) == 3840 + 7680);
	CHECK(added_start(100) == 3840 + 7680 + 3840);
	CHECK(added_start(20 * 3840 + 5) == 20 * 3840);

	beat.edits.undo();
	CHECK(beat.drum_track().pattern_clips.size() == 4);
}

TEST_CASE("a pattern clip shows the notes it plays, in a row per used sound")
{
	Beat beat;
	const auto shown = clip_notes(beat.drum_track(), *beat.project.find_pattern_clip(beat.clip));

	CHECK(shown.rows == 2);
	REQUIRE(shown.notes.size() == 4);
	CHECK(shown.notes[0].start == 3840 - 960);
	CHECK(shown.notes[2].start == 3840 - 960 + swung_position(STEP_TICKS, 0.5625f));
	CHECK(shown.notes[2].row == 1);
}

TEST_CASE("a stroke over steps is one undo")
{
	Beat beat;
	const auto notes = beat.project.find_pattern(beat.verse)->notes;
	beat.steps.begin_stroke();

	for (int step = 4; step < 8; ++step)
		beat.steps.set_step({beat.verse, 36, step * STEP_TICKS}, true);

	CHECK(beat.project.find_pattern(beat.verse)->notes.size() == notes.size() + 4);
	beat.steps.begin_stroke();
	beat.steps.set_step({beat.verse, 36, 4 * STEP_TICKS}, false);
	CHECK(beat.project.find_pattern(beat.verse)->notes.size() == notes.size() + 3);

	beat.edits.undo();
	beat.edits.undo();
	CHECK(beat.project.find_pattern(beat.verse)->notes == notes);
}

TEST_CASE("knobs and delete work only on the selected steps")
{
	Beat beat;
	const Step kick{beat.verse, 36, 0};
	const Step hat{beat.verse, 42, STEP_TICKS};
	beat.selection.select_only(beat.clip);
	beat.selection.toggle(kick);
	CHECK(beat.selection.contains(beat.clip));

	beat.steps.set_selected("Step Tune", &Note::tune, 5.0f);
	CHECK(juce::exactlyEqual(find_note(beat.project, kick)->tune, 5.0f));
	CHECK(juce::exactlyEqual(find_note(beat.project, hat)->tune, 2.0f));

	beat.steps.remove_selected();
	CHECK(find_note(beat.project, kick) == nullptr);
	CHECK(find_note(beat.project, hat) != nullptr);
	CHECK(beat.selection.steps.empty());
}

TEST_CASE("whole clips follow the length of their pattern up to the next clip")
{
	Beat beat;
	beat.patterns.set_clip_end(beat.clip, 3840 + 1000);
	beat.patterns.add_to_track(beat.verse, 2 * 3840);
	beat.patterns.add_to_track(beat.verse, 3 * 3840);
	beat.steps.set_step({beat.verse, 36, 15 * STEP_TICKS}, true);
	const auto& clips = beat.drum_track().pattern_clips;

	beat.steps.set_length(beat.verse, 2 * 3840);
	CHECK(clips[0].length == 1000);
	CHECK(clips[1].length == 3840);
	CHECK(clips[2].length == 2 * 3840);

	beat.steps.set_length(beat.verse, 1920);
	CHECK(clips[1].length == 1920);
	CHECK(clips[2].length == 1920);
	CHECK(beat.project.find_pattern(beat.verse)->notes.size() == 3);

	for (const auto position : hit_positions(drum_events(beat.drum_track(), beat.drum_track().sounds[0], {}, RATE, RATE)))
		CHECK(samples_to_ticks(position, {}, RATE) % 1920 == 0);
}

TEST_CASE("the playing position follows the offset of the clip and the shown pattern")
{
	Beat beat;
	const auto& rack = beat.drum_track();
	CHECK_FALSE(playing_position(rack, beat.verse, 0));
	CHECK(playing_position(rack, beat.verse, 3840) == 960);
	CHECK(playing_position(rack, beat.verse, 3840 + 2880) == 0);
}

TEST_CASE("quarters with notes off the grid keep cells that fit them")
{
	Pattern pattern;
	pattern.length = 3840;
	pattern.notes = {{960 + 320, 320, 36}, {960 + 640, 320, 36}, {1920, 240, 36}};

	const auto mixed = step_cells(pattern, 36, {});
	REQUIRE(mixed.size() == 4 + 3 + 4 + 4);
	CHECK(mixed[3] == StepCell{720, 240});
	CHECK(mixed[4] == StepCell{960, 320});
	CHECK(mixed[6] == StepCell{1600, 320});
	CHECK(mixed[7] == StepCell{1920, 240});
	CHECK(step_cells(pattern, 42, {}).size() == 16);

	pattern.division = GridDivision::eighth;
	CHECK(step_cells(pattern, 36, {}).size() == 2 + 3 + 2 + 2);

	pattern.length = 2 * 3360;
	const auto seven_eighths = step_cells(pattern, 42, {7, 8});
	CHECK(seven_eighths.back().end() == pattern.length);
}

TEST_CASE("a new sound doesn't take over the notes of a deleted one")
{
	Beat beat;
	beat.edits.begin("Delete").remove_track(beat.kick);
	auto edit = beat.edits.begin("Add");
	const auto added = beat.drums.add_sound(edit, beat.rack, "Snare", "audio/Snare.wav");
	CHECK(beat.project.find_track(added)->sample.pitch != 36);
}

TEST_CASE("the loop goes to the selected clip, then the looped one, then the one at the playhead")
{
	Beat beat;
	beat.patterns.add_to_track(beat.verse, 5 * 3840);
	const auto second = beat.drum_track().pattern_clips[1].id;

	CHECK(beat.patterns.loop_range(beat.verse, 0)->start == 3840);
	CHECK(beat.patterns.loop_range(beat.verse, 5 * 3840)->start == 5 * 3840);

	beat.project.loop = *beat.patterns.loop_range(beat.verse, 5 * 3840);
	CHECK(beat.patterns.loop_range(beat.verse, 0)->start == 5 * 3840);

	beat.selection.select_only(beat.clip);
	CHECK(beat.patterns.loop_range(beat.verse, 0)->start == 3840);

	beat.patterns.remove_pattern(beat.verse);
	CHECK(beat.selection.clips.empty());
	CHECK(beat.project.find_pattern_clip(second) == nullptr);
	CHECK_FALSE(beat.patterns.loop_range(beat.verse, 0));
}

TEST_CASE("triplets and sixteenths mix in one pattern and swing leaves triplets alone")
{
	Beat beat;
	beat.steps.set_grid(beat.verse, {GridDivision::eighth, true});
	const auto length = step_length({GridDivision::eighth, true}, {});
	CHECK(length == 320);

	beat.steps.set_step({beat.verse, 36, 320}, true, length);
	beat.steps.set_step({beat.verse, 36, 640}, true, length);
	CHECK(beat.project.find_pattern(beat.verse)->notes.size() == 4);
	CHECK(swung_position(320, 0.75f) == 320);
	CHECK(swung_position(640, 0.75f) == 640);
	CHECK(swung_position(240, 0.75f) == 360);

	const auto loaded = read_project(write_project(beat.project, "test"));
	REQUIRE(loaded);
	CHECK(loaded->project.find_pattern(beat.verse)->triplets);
	CHECK(loaded->project.find_pattern(beat.verse)->division == GridDivision::eighth);
}

TEST_CASE("a repeated step plays evenly inside its length")
{
	Beat beat;
	beat.steps.set_swing(beat.verse, Pattern::NO_SWING);
	beat.patterns.set_clip_start(beat.clip, 0);
	beat.steps.set_repeats({beat.verse, 36, 0}, 3);
	const auto events = drum_events(beat.drum_track(), beat.drum_track().sounds[0], {}, RATE, RATE);
	std::vector<std::int64_t> hits;

	for (const auto& event : events)
		if (event.is_hit)
			hits.push_back(samples_to_ticks(event.position, {}, RATE));

	const auto start = beat.project.find_pattern_clip(beat.clip)->start;
	REQUIRE(hits.size() >= 3);
	CHECK(hits[0] == start);
	CHECK(hits[1] == start + 80);
	CHECK(hits[2] == start + 160);

	beat.steps.set_repeats({beat.verse, 36, 0}, 100);
	CHECK(find_note(beat.project, {beat.verse, 36, 0})->repeats == Note::MAX_REPEATS);
	CHECK(read_project(write_project(beat.project, "test"))->project.find_pattern(beat.verse)->notes == beat.project.find_pattern(beat.verse)->notes);
}

TEST_CASE("each hit of a repeated step has its own velocity and the step's velocity moves them together")
{
	Beat beat;
	const Step step{beat.verse, 36, 0};
	beat.patterns.set_clip_start(beat.clip, 0);
	beat.steps.set_velocity(step, 0.8f);
	beat.steps.set_repeats(step, 3);
	beat.steps.set_repeat_velocity(step, 0, 0.4f);
	beat.steps.set_repeat_velocity(step, 1, 0.6f);
	beat.steps.set_repeat_velocity(step, 3, 0.1f);

	const auto* note = find_note(beat.project, step);
	CHECK(note->velocity_of(0) == Catch::Approx(0.4f));
	CHECK(note->velocity_of(1) == Catch::Approx(0.6f));
	CHECK(note->velocity_of(2) == Catch::Approx(0.8f));

	const auto events = drum_events(beat.drum_track(), beat.drum_track().sounds[0], {}, RATE, RATE);
	REQUIRE(events.size() >= 3);
	CHECK(events[1].gains.left / events[0].gains.left == Catch::Approx(2.25f));
	CHECK(events[2].gains.left / events[0].gains.left == Catch::Approx(4.0f));

	const auto loaded = read_project(write_project(beat.project, "test"));
	REQUIRE(loaded);
	const auto* loaded_note = find_note(loaded->project, step);
	REQUIRE(loaded_note != nullptr);
	CHECK(loaded_note->velocity_of(0) == Catch::Approx(0.4f));
	CHECK(loaded_note->velocity_of(1) == Catch::Approx(0.6f));

	beat.steps.set_velocity(step, 0.6f);
	note = find_note(beat.project, step);
	CHECK(note->velocity_of(0) == Catch::Approx(0.2f));
	CHECK(note->velocity_of(1) == Catch::Approx(0.4f));
	CHECK(note->velocity_of(2) == Catch::Approx(0.6f));
}

TEST_CASE("an offset plays a step earlier or later and leaves it on the grid")
{
	Beat beat;
	const Step first{beat.verse, 36, 0};
	const Step snare{beat.verse, 36, 960};
	beat.patterns.set_clip_start(beat.clip, 0);
	beat.steps.set_swing(beat.verse, Pattern::NO_SWING);
	beat.steps.set_step(snare, true);
	const auto start = beat.project.find_pattern_clip(beat.clip)->start;

	const auto hit_times = [&] {
		std::vector<std::int64_t> times;

		for (const auto& event : drum_events(beat.drum_track(), beat.drum_track().sounds[0], {}, RATE, RATE))
			if (event.is_hit)
				times.push_back(samples_to_ticks(event.position, {}, RATE) - start);

		return times;
	};

	const auto plays_at = [&](std::int64_t tick) { return std::ranges::count(hit_times(), tick) == 1; };
	REQUIRE(plays_at(960));

	beat.steps.set_offset(snare, 0.25f);
	CHECK(plays_at(1020));
	CHECK_FALSE(plays_at(960));
	CHECK(find_note(beat.project, snare) != nullptr);
	CHECK(step_cells(*beat.project.find_pattern(beat.verse), 36, {}).size() == 16);

	beat.steps.set_offset(snare, -2.0f);
	CHECK(find_note(beat.project, snare)->offset == -120);
	CHECK(plays_at(840));

	beat.steps.set_offset(first, -0.5f);
	CHECK(find_note(beat.project, first)->offset == 0);

	const auto loaded = read_project(write_project(beat.project, "test"));
	REQUIRE(loaded);
	CHECK(find_note(loaded->project, snare)->offset == -120);
}
