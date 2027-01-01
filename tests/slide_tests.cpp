#include "core/audio/note_events.h"
#include "core/editing/note_editor.h"
#include "core/editing/track_editor.h"
#include "core/project/note_slides.h"
#include "core/saving/project_file.h"
#include "engine/playback/mix_renderer.h"
#include "engine/plugins/builtin/synth.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace
{
	constexpr double RATE = 48000.0;
	constexpr std::int64_t BEAT = TICKS_PER_BEAT;
	constexpr int BEAT_SAMPLES = 24000;
	constexpr int BLOCK = 500;
	constexpr int C4 = 60;
	constexpr int CENTRE = 8192;

	Note note(int id, std::int64_t position, std::int64_t length, int pitch, bool is_slide = false)
	{
		Note made;
		made.position = position;
		made.length = length;
		made.pitch = pitch;
		made.id = NoteId{id};
		made.is_slide = is_slide;
		return made;
	}

	MidiClip clip_of(std::vector<Note> notes)
	{
		return {ClipId{1}, 0, 0, 16 * BEAT, std::move(notes)};
	}

	struct Message
	{
		std::int64_t at = 0;
		int wheel = 0;
		bool is_note_on = false;
	};

	struct Performance
	{
		Performance(const MidiClip& clip, int wheel_range) : notes(note_events({clip}, {}, RATE)), bends(note_bends({clip}, {}, RATE, wheel_range)) {}

		void play(std::int64_t from, std::int64_t to)
		{
			for (auto position = from; position < to; position += BLOCK) {
				juce::MidiBuffer events;
				played.turn_wheel(bends, position, BLOCK, events, 0);
				played.play(notes, position, BLOCK, events, 0, position);
				played.bend_voices(bends, position, BLOCK, events, 0);
				keep(events, position);
			}
		}

		void keep(const juce::MidiBuffer& events, std::int64_t position)
		{
			for (const auto& event : events) {
				if (const auto bend = VoiceBend::parse(event.data, event.numBytes))
					voices.push_back(*bend);
				else if (const auto message = event.getMessage(); message.isPitchWheel() || message.isNoteOn())
					messages.push_back({position + event.samplePosition, message.isPitchWheel() ? message.getPitchWheelValue() : 0, message.isNoteOn()});
			}
		}

		std::vector<NoteEvent> notes;
		NoteBends bends;
		PlayedNotes played;
		std::vector<Message> messages;
		std::vector<VoiceBend> voices;
	};

	double heard_hertz(const std::vector<float>& sound, int from, int count)
	{
		auto crossings = 0;

		for (int index = from + 1; index < from + count; ++index)
			crossings += sound[(size_t) index - 1] < 0.0f && sound[(size_t) index] >= 0.0f;

		return crossings * RATE / count;
	}
}

TEST_CASE("a slide pulls the sounding note and doesn't play")
{
	const auto clip = clip_of({note(1, 0, 4 * BEAT, C4), note(2, BEAT, BEAT, C4 + 12, true), note(3, 3 * BEAT, BEAT / 2, C4 + 5, true)});
	const auto slides = note_slides(clip);
	REQUIRE(slides.size() == 2);
	CHECK(slides[0].at(BEAT + BEAT / 2) == Catch::Approx(6.0f));
	CHECK(slides[1].from == Catch::Approx(12.0f));
	CHECK(slides[1].to == Catch::Approx(5.0f));
	CHECK(note_events({clip}, {}, RATE).size() == 1);
}

TEST_CASE("slides under a chord take the nearest notes, one each")
{
	const auto slides = note_slides(clip_of({note(1, 0, 4 * BEAT, 60), note(2, 0, 4 * BEAT, 64), note(3, BEAT, BEAT, 62, true), note(4, BEAT, BEAT, 65, true)}));
	REQUIRE(slides.size() == 2);
	CHECK(slides[0].note == NoteId{1});
	CHECK(slides[1].note == NoteId{2});
}

TEST_CASE("a slide with nothing under it does nothing")
{
	CHECK(note_slides(clip_of({note(1, 0, BEAT, C4), note(2, BEAT, BEAT, 65, true)})).empty());
}

TEST_CASE("a slide that starts during another one takes over from where it got")
{
	const auto slides = note_slides(clip_of({note(1, 0, 4 * BEAT, C4), note(2, BEAT, 2 * BEAT, C4 + 12, true), note(3, 2 * BEAT, BEAT, C4, true)}));
	REQUIRE(slides.size() == 2);
	CHECK(slides[0].end == 2 * BEAT);
	CHECK(slides[0].to == Catch::Approx(6.0f));
	CHECK(slides[1].from == Catch::Approx(6.0f));
	CHECK(slides[1].to == Catch::Approx(0.0f));
}

TEST_CASE("plugins get a pitch wheel glide that the next note resets first")
{
	Performance performance(clip_of({note(1, 0, 2 * BEAT, C4), note(2, BEAT, BEAT / 2, C4 + 1, true), note(3, 2 * BEAT, BEAT, C4)}), 2);
	performance.play(0, 3 * BEAT_SAMPLES);
	const auto& messages = performance.messages;
	REQUIRE(messages.size() > 20);
	CHECK(messages[0].is_note_on);
	CHECK(messages[1].at >= BEAT_SAMPLES);
	CHECK(messages[1].at <= BEAT_SAMPLES + 128);

	for (size_t index = 2; index + 2 < messages.size(); ++index)
		CHECK(messages[index].wheel > messages[index - 1].wheel);

	const auto& last = messages[messages.size() - 3];
	CHECK(last.wheel == CENTRE + CENTRE / 2);
	CHECK(last.at <= BEAT_SAMPLES + BEAT_SAMPLES / 2 + 64);
	CHECK(messages[messages.size() - 2].wheel == CENTRE);
	CHECK(messages[messages.size() - 2].at == 2 * BEAT_SAMPLES);
	CHECK(messages.back().is_note_on);
	CHECK(performance.voices.empty());
}

TEST_CASE("a slide past the bend range stops at its edge")
{
	Performance performance(clip_of({note(1, 0, 2 * BEAT, C4), note(2, BEAT, BEAT / 2, C4 - 12, true)}), 2);
	performance.play(0, 2 * BEAT_SAMPLES);
	CHECK(performance.messages.back().wheel == 0);
}

TEST_CASE("stopping or removing a slide brings the pitch wheel back")
{
	const auto clip = clip_of({note(1, 0, 4 * BEAT, C4), note(2, BEAT, BEAT, C4 + 2, true)});
	Performance performance(clip, 2);
	performance.play(0, 2 * BEAT_SAMPLES);
	juce::MidiBuffer events;
	performance.played.release_into(events, 0);
	performance.keep(events, 0);
	CHECK(performance.messages.back().wheel == CENTRE);

	performance.play(0, 2 * BEAT_SAMPLES);
	CHECK(performance.messages.back().wheel > CENTRE);
	performance.bends = {{}, 2};
	performance.play(2 * BEAT_SAMPLES, 2 * BEAT_SAMPLES + BLOCK);
	CHECK(performance.messages.back().wheel == CENTRE);
}

TEST_CASE("our synth slides one note of a chord and keeps the other")
{
	auto synth = std::make_shared<Synth>();
	synth->prepare({RATE, BLOCK});
	TrackPlayback track;
	track.channels = 2;
	const auto clip = clip_of({note(1, 0, 4 * BEAT, 69), note(2, BEAT, BEAT / 2, 81, true)});
	track.notes = note_events({clip}, {}, RATE);
	track.bends = note_bends({clip}, {}, RATE, 0);
	track.plugins = std::make_shared<PluginChain>(std::vector<PluginChain::Slot>{{synth, false, 1, true}});
	EngineSnapshot snapshot;
	snapshot.tracks.push_back(track);
	MixRenderer renderer;
	Transport transport;
	transport.play();
	std::vector<float> sound;

	while (sound.size() < 3 * BEAT_SAMPLES) {
		const auto block = transport.advance(BLOCK);
		std::vector<float> left(BLOCK), right(BLOCK);
		float* outputs[]{left.data(), right.data()};
		renderer.render(snapshot, {}, outputs, 2, block.length, block);
		sound.insert(sound.end(), left.begin(), left.end());
	}

	CHECK(heard_hertz(sound, 4800, 14400) == Catch::Approx(440.0).margin(5.0));
	CHECK(heard_hertz(sound, 2 * BEAT_SAMPLES, 14400) == Catch::Approx(880.0).margin(5.0));

	const auto chord = note_bends({clip_of({note(1, 0, 4 * BEAT, 60), note(2, 0, 4 * BEAT, 64), note(3, BEAT, BEAT, 65, true)})}, {}, RATE, 0);
	REQUIRE(chord.sorted.size() == 1);
	CHECK(chord.sorted[0].pitch == 64);
}

TEST_CASE("slides and the bend range are saved, and toggling is one undo step")
{
	Project project;
	EditHistory edits{project};
	Selection selection;
	TrackEditor tracks{project, edits, selection};
	NoteEditor notes{project, edits, selection};
	const auto keys = tracks.add({"Keys", TrackChannels::stereo, {}, TrackKind::instrument});
	const auto clip = notes.add_clip(keys, 0);
	notes.add_note(clip, 0, BEAT, C4);
	notes.toggle_slides();
	notes.set_bend_range(keys, 12);
	const auto loaded = read_project(write_project(project, "test"))->project;
	CHECK(loaded.tracks.front().midi_clips.front().notes.front().is_slide);
	CHECK(loaded.tracks.front().bend_range == 12);

	edits.undo();
	edits.undo();
	CHECK(!project.find_midi_clip(clip)->notes.front().is_slide);
	notes.toggle_slides();
	notes.toggle_slides();
	CHECK(!project.find_midi_clip(clip)->notes.front().is_slide);
}

TEST_CASE("a velocity line changes the notes it passes, or only several selected ones")
{
	Project project;
	EditHistory edits{project};
	Selection selection;
	TrackEditor tracks{project, edits, selection};
	NoteEditor notes{project, edits, selection};
	const auto clip = notes.add_clip(tracks.add({"Keys", TrackChannels::stereo, {}, TrackKind::instrument}), 0);
	std::vector<NoteId> ids;

	for (int index = 0; index < 5; ++index)
		ids.push_back(notes.add_note(clip, index * BEAT, BEAT / 2, C4));

	const auto velocity = [&](int index) { return project.find_midi_clip(clip)->find_note(ids[(size_t) index])->velocity; };
	notes.begin_velocity_line(clip);
	notes.draw_velocity_line({0.0, 4.0 * BEAT, 1.0f, 0.2f, 0.0});
	CHECK(velocity(4) == Catch::Approx(0.2f));
	notes.draw_velocity_line({0.0, 2.0 * BEAT, 1.0f, 0.2f, 0.0});
	CHECK(velocity(0) == Catch::Approx(1.0f));
	CHECK(velocity(1) == Catch::Approx(0.6f));
	CHECK(velocity(2) == Catch::Approx(0.2f));
	CHECK(velocity(4) == Catch::Approx(NoteEditor::NEW_VELOCITY));

	selection.select_notes({{clip, ids[0]}, {clip, ids[4]}});
	notes.begin_velocity_line(clip);
	notes.draw_velocity_line({4.0 * BEAT, 0.0, 0.5f, 0.3f, 0.0});
	CHECK(velocity(0) == Catch::Approx(0.3f));
	CHECK(velocity(1) == Catch::Approx(0.6f));
	CHECK(velocity(4) == Catch::Approx(0.5f));
}
