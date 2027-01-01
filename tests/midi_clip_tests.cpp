#include "core/audio/note_events.h"
#include "core/clipboard.h"
#include "core/editing/clip_editor.h"
#include "core/editing/track_editor.h"
#include "core/project/clip_notes.h"
#include "core/saving/project_file.h"
#include "engine/playback/mix_renderer.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

namespace
{
	constexpr double RATE = 48000.0;
	constexpr int BLOCK = 480;
	constexpr int BEAT = TICKS_PER_BEAT;
	constexpr int BEAT_SAMPLES = 24000;
	constexpr int C4 = 60;
	constexpr int E4 = 64;
	constexpr int G4 = 67;
	constexpr int ALWAYS_AWAKE = 1 << 30;

	Note note(std::int64_t position, std::int64_t length, int pitch, float velocity = 1.0f)
	{
		Note made;
		made.position = position;
		made.length = length;
		made.pitch = pitch;
		made.velocity = velocity;
		return made;
	}

	struct Song
	{
		Project project;
		EditHistory edits{project};
		Selection selection;
		Clipboard clipboard;
		TrackEditor tracks{project, edits, selection};
		ClipEditor clips{project, edits, selection};
		TrackId keys = tracks.add({"Keys", TrackChannels::stereo, {}, TrackKind::instrument});
		ClipId clip = add_clip();

		ClipId add_clip()
		{
			project.sample_rate = RATE;
			auto edit = edits.begin("Add");
			const auto id = edit.add_midi_clip(keys, {{}, 4 * BEAT, 0, 4 * BEAT, {note(0, BEAT, C4), note(BEAT, 2 * BEAT, E4, 0.5f), note(3 * BEAT, BEAT, G4)}});
			edit.commit();
			selection.select_only(id);
			return id;
		}

		const std::vector<MidiClip>& midi_clips() const { return project.find_track(keys)->midi_clips; }
		std::vector<NoteEvent> events() const { return note_events(midi_clips(), project.tempo, RATE); }
	};

	struct Heard
	{
		std::int64_t at = 0;
		int pitch = 0;
		bool is_on = false;

		bool operator==(const Heard&) const = default;
	};

	class Listener : public PluginProcessor
	{
	public:
		explicit Listener(int latency = 0) : latency(latency) {}

		void prepare(const PluginProcessContext&) override {}
		int latency_samples() const override { return latency; }
		int tail_samples() const override { return ALWAYS_AWAKE; }

		void receive(const juce::MidiBuffer& events, int start, int count) override
		{
			for (const auto& event : events)
				if (const auto message = event.getMessage(); event.samplePosition >= start && event.samplePosition < start + count && message.isNoteOnOrOff())
					heard.push_back({now + event.samplePosition - start, message.getNoteNumber(), message.isNoteOn()});
		}

		void process(juce::AudioBuffer<float>&, int sample_count, const PluginPlayhead&) override { now += sample_count; }

		std::vector<Heard> heard;

	private:
		int latency = 0;
		std::int64_t now = 0;
	};

	struct Stage
	{
		explicit Stage(std::vector<NoteEvent> notes, int latency = 0) : listener(std::make_shared<Listener>(latency))
		{
			TrackPlayback track;
			track.channels = 2;
			track.notes = std::move(notes);
			track.plugins = std::make_shared<PluginChain>(std::vector<PluginChain::Slot>{{listener, false, 1, true}});
			snapshot.tracks.push_back(track);
		}

		void run(int blocks)
		{
			for (int block = 0; block < blocks; ++block)
				for (int done = 0; done < BLOCK;) {
					const auto advanced = transport.advance(BLOCK - done);
					std::vector<float> left(BLOCK), right(BLOCK);
					float* outputs[]{left.data(), right.data()};
					renderer.render(snapshot, {}, outputs, 2, advanced.length, advanced);
					done += advanced.length;
				}
		}

		bool nothing_hangs() const
		{
			std::map<int, bool> down;

			for (const auto& event : listener->heard)
				down[event.pitch] = event.is_on;

			return std::ranges::none_of(down, [](const auto& entry) { return entry.second; });
		}

		std::shared_ptr<Listener> listener;
		EngineSnapshot snapshot;
		MixRenderer renderer;
		Transport transport;
	};
}

TEST_CASE("notes start and end on their samples, across blocks")
{
	Stage stage({{100, 700, C4, 100}, {480, 500, E4, 100}, {959, 960, G4, 100}});
	stage.transport.play();
	stage.run(4);
	CHECK(stage.listener->heard == std::vector<Heard>{{100, C4, true}, {480, E4, true}, {500, E4, false}, {700, C4, false}, {959, G4, true}, {960, G4, false}});
}

TEST_CASE("a repeated pitch is let go before it plays again")
{
	Stage stage({{0, 300, C4, 100}, {200, 900, C4, 100}});
	stage.transport.play();
	stage.run(3);
	CHECK(stage.listener->heard == std::vector<Heard>{{0, C4, true}, {200, C4, false}, {200, C4, true}, {900, C4, false}});
}

TEST_CASE("a loop cuts notes at its end and plays from its start, to the sample")
{
	Stage stage({{0, 100000, C4, 100}, {1000, 1100, E4, 100}});
	stage.transport.set_loop({true, 0, 700});
	stage.transport.play();
	stage.run(3);
	CHECK(stage.listener->heard == std::vector<Heard>{{0, C4, true}, {700, C4, false}, {700, C4, true}, {1400, C4, false}, {1400, C4, true}});
}

TEST_CASE("a loop is cut to the sample when notes are read ahead")
{
	Stage stage({{0, 100000, C4, 100}}, 100);
	stage.transport.set_loop({true, 0, 960});
	stage.transport.play();
	stage.run(4);
	CHECK(stage.listener->heard == std::vector<Heard>{{0, C4, true}, {860, C4, false}, {860, C4, true}, {1820, C4, false}, {1820, C4, true}});
}

TEST_CASE("no played note hangs")
{
	Stage stage({{0, 100000, C4, 100}});
	stage.transport.play();
	stage.run(2);
	REQUIRE_FALSE(stage.nothing_hangs());

	SECTION("stop")
	{
		stage.transport.stop();
	}

	SECTION("locate")
	{
		stage.transport.locate(200000);
	}

	SECTION("the note is deleted")
	{
		stage.snapshot.tracks[0].notes.clear();
	}

	SECTION("the note is cut before the playhead")
	{
		stage.snapshot.tracks[0].notes[0].end = 500;
	}

	SECTION("rebuilt chain")
	{
		stage.snapshot.tracks[0].notes.clear();
		stage.snapshot.tracks[0].plugins = std::make_shared<PluginChain>(stage.snapshot.tracks[0].plugins->slots());
	}

	stage.run(1);
	CHECK(stage.nothing_hangs());
}

TEST_CASE("the first note isn't lost when notes are read ahead")
{
	Stage stage({{0, 2000, C4, 100}, {0, 50, G4, 100}, {1000, 1500, E4, 100}}, 100);
	stage.transport.play();
	stage.run(5);
	CHECK(stage.listener->heard == std::vector<Heard>{{0, C4, true}, {900, E4, true}, {1400, E4, false}, {1900, C4, false}});
}

TEST_CASE("a sounding note follows its new end and ignores other edits")
{
	Stage stage({{0, 100000, C4, 100}});
	stage.transport.play();
	stage.run(1);
	stage.snapshot.tracks[0].notes = {{0, 100000, C4, 100}, {5000, 6000, E4, 100}};
	stage.run(1);
	CHECK(stage.listener->heard.size() == 1);

	stage.snapshot.tracks[0].notes = {{0, 1000, C4, 100}};
	stage.run(1);
	CHECK(stage.listener->heard == std::vector<Heard>{{0, C4, true}, {1000, C4, false}});
}

TEST_CASE("playing from the middle doesn't start older notes")
{
	Stage stage({{0, 2000, C4, 100}, {1000, 1500, E4, 100}});
	stage.transport.locate(500);
	stage.transport.play();
	stage.run(5);
	CHECK(stage.listener->heard == std::vector<Heard>{{500, E4, true}, {1000, E4, false}});
}

TEST_CASE("too many notes at once are dropped instead of growing the buffer")
{
	Stage stage(std::vector<NoteEvent>(5000, NoteEvent{10, 20, C4, 100}));
	stage.transport.play();
	stage.run(1);
	CHECK(stage.listener->heard.size() == 2 * PlayedNotes::MAX_STARTS);
	CHECK(stage.nothing_hangs());
}

TEST_CASE("an auditioned key plays its track only, also when stopped, and stopping lets it go")
{
	Stage stage({});
	stage.snapshot.tracks[0].instrument_track = 7;
	stage.renderer.auditioned_keys.push({3, E4, 100});
	stage.renderer.auditioned_keys.push({7, C4, 100});
	stage.run(1);
	CHECK(stage.listener->heard == std::vector<Heard>{{0, C4, true}});

	stage.renderer.auditioned_keys.push({7, C4, 0});
	stage.run(1);
	CHECK(stage.listener->heard.back() == Heard{BLOCK, C4, false});

	stage.transport.play();
	stage.renderer.auditioned_keys.push({7, G4, 100});
	stage.run(1);
	stage.transport.stop();
	stage.run(1);
	CHECK(stage.nothing_hangs());
}

TEST_CASE("a clip's notes become events at the device's rate")
{
	Song song;
	const auto events = song.events();
	REQUIRE(events.size() == 3);
	CHECK(events[0].start == 4 * BEAT_SAMPLES);
	CHECK(events[0].end == 5 * BEAT_SAMPLES);
	CHECK(events[0].velocity == 127);
	CHECK(events[1].velocity == 64);
}

TEST_CASE("a clip's velocity shifts all its notes and keeps their own")
{
	Song song;
	song.clips.set_velocity_offset(song.clip, -40);
	auto events = song.events();
	CHECK(events[0].velocity == 87);
	CHECK(events[1].velocity == 24);
	CHECK(juce::exactlyEqual(song.midi_clips()[0].notes[1].velocity, 0.5f));
	CHECK(read_project(write_project(song.project, "test"))->project.tracks.front().midi_clips[0].velocity_offset == -40);

	song.clips.set_velocity_offset(song.clip, -500);
	events = song.events();
	CHECK(events[0].velocity == 1);

	song.edits.undo();
	CHECK(song.midi_clips()[0].velocity_offset == 0);
}

TEST_CASE("trimming hides notes and gives them back")
{
	Song song;
	song.clips.set_midi_start(song.clip, 5 * BEAT);
	song.clips.set_midi_end(song.clip, 6 * BEAT);
	auto events = song.events();
	REQUIRE(events.size() == 1);
	CHECK(events[0].pitch == E4);
	CHECK(events[0].start == 5 * BEAT_SAMPLES);
	CHECK(events[0].end == 6 * BEAT_SAMPLES);

	song.clips.set_midi_start(song.clip, 2 * BEAT);
	song.clips.set_midi_end(song.clip, 10 * BEAT);
	events = song.events();
	REQUIRE(events.size() == 3);
	CHECK(events[0].start == 4 * BEAT_SAMPLES);
	CHECK(events[2].end == 8 * BEAT_SAMPLES);

	song.clips.set_midi_end(song.clip, 0);
	CHECK(song.midi_clips()[0].length == MidiClip::MIN_LENGTH);
}

TEST_CASE("splitting shortens the note under the cut")
{
	Song song;
	song.clips.split_selected(6 * BEAT_SAMPLES, RATE);
	REQUIRE(song.midi_clips().size() == 2);
	const auto events = song.events();
	REQUIRE(events.size() == 3);
	CHECK(events[1].end == 6 * BEAT_SAMPLES);
	CHECK(events[2].start == 7 * BEAT_SAMPLES);

	song.edits.undo();
	CHECK(song.midi_clips().size() == 1);
	CHECK(song.events()[1].end == 7 * BEAT_SAMPLES);
}

TEST_CASE("a copy has its own notes")
{
	Song song;
	song.clips.duplicate_selected(RATE);
	song.clipboard.copy(song.selection, song.project, RATE);
	song.clips.paste_clips(song.clipboard, 0, RATE);
	REQUIRE(song.midi_clips().size() == 3);
	CHECK(song.midi_clips()[1].start == 8 * BEAT);
	CHECK(song.midi_clips()[2].start == 0);

	song.edits.begin("Notes").set(song.clip, &MidiClip::notes, std::vector<Note>{});
	CHECK(song.midi_clips()[0].notes.empty());
	CHECK(song.midi_clips()[1].notes.size() == 3);
}

TEST_CASE("MIDI clips move in time and only to instrument tracks")
{
	Song song;
	const auto guitar = song.tracks.add({"Guitar", TrackChannels::mono, {}});
	const auto organ = song.tracks.add({"Organ", TrackChannels::stereo, {}, TrackKind::instrument});
	song.selection.select_only(song.clip);
	const auto to_guitar = song.project.index_of(guitar) - song.project.index_of(song.keys);
	const auto to_organ = song.project.index_of(organ) - song.project.index_of(song.keys);

	CHECK(song.clips.limit_move({0, to_guitar}, RATE).track_offset == 0);
	song.clips.move_selected({-100 * BEAT_SAMPLES, to_organ}, RATE);
	CHECK(song.midi_clips().empty());
	CHECK(song.project.find_midi_clip(song.clip)->start == 0);
	CHECK(song.project.find_track_of(song.clip)->id == organ);

	song.edits.undo();
	REQUIRE(song.midi_clips().size() == 1);
	CHECK(song.midi_clips()[0].start == 4 * BEAT);

	song.clips.remove_selected();
	CHECK(song.midi_clips().empty());
	CHECK(song.selection.clips.empty());
	song.edits.undo();
	CHECK(song.midi_clips()[0].notes.size() == 3);

	auto edit = song.edits.begin("Add");
	CHECK_FALSE(edit.add_midi_clip(guitar, {}).is_valid());
}

TEST_CASE("MIDI clips survive writing and reading back")
{
	Song song;
	song.clips.set_midi_start(song.clip, 2 * BEAT);
	const auto text = write_project(song.project, "test");
	const auto loaded = read_project(text);
	REQUIRE(loaded);
	CHECK(loaded->problems.isEmpty());
	const auto& clip = loaded->project.tracks.front().midi_clips.at(0);
	const auto& original = song.midi_clips()[0];
	CHECK(clip.id == original.id);
	CHECK(clip.start == original.start);
	CHECK(clip.offset == -2 * BEAT);
	CHECK(clip.length == original.length);
	CHECK(clip.notes == original.notes);
	CHECK(project_end(loaded->project, RATE) == 8 * BEAT_SAMPLES);

	const auto broken = read_project(text.replace("\"length\": " + juce::String(original.length), "\"length\": 0"));
	REQUIRE(broken);
	CHECK(broken->problems.size() == 1);
	CHECK(broken->project.tracks.front().midi_clips.empty());
}

TEST_CASE("a clip shows its notes from the highest down, on the same rows when trimmed")
{
	Song song;
	song.clips.set_midi_start(song.clip, 5 * BEAT);
	const auto shown = clip_notes(song.midi_clips()[0]);
	CHECK(shown.rows == G4 - C4 + 1);
	REQUIRE(shown.notes.size() == 2);
	CHECK(shown.notes[0].start == 0);
	CHECK(shown.notes[0].row == G4 - E4);
	CHECK(shown.notes[1].row == 0);
	CHECK(clip_notes(MidiClip{}).rows == 0);
}
