#include "core/audio/drum_events.h"
#include "core/editors.h"
#include "core/project/project_file.h"
#include "core/project/routing.h"
#include "engine/mix_renderer.h"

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
	const auto& rack = beat.drums();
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
