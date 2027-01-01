#include "core/audio/midi_take.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

namespace
{
	constexpr double RATE = 48000.0;
	constexpr int BLOCK = 480;
	constexpr int BEAT = 24000;
	constexpr int LATENCY = 960;
	constexpr int KEYBOARD = 1;
	constexpr int OTHER_KEYBOARD = 2;
	constexpr int C4 = 60;
	constexpr int E4 = 64;
	const Tempo TEMPO;

	struct Take
	{
		Take()
		{
			session.midi_takes.push_back(std::make_unique<MidiRecordingTake>());
			session.midi_takes[0]->source = KEYBOARD;
		}

		void play(std::int64_t when, const juce::MidiMessage& message, int source = KEYBOARD)
		{
			MidiInputEvent event{.source = source, .sample = (int) (when % BLOCK), .size = (size_t) message.getRawDataSize()};
			std::copy_n(message.getRawData(), event.size, event.bytes.begin());
			events[when / BLOCK].push_back(event);
		}

		void press(std::int64_t when, int pitch, int source = KEYBOARD) { play(when, juce::MidiMessage::noteOn(1, pitch, 1.0f), source); }
		void lift(std::int64_t when, int pitch) { play(when, juce::MidiMessage::noteOff(1, pitch)); }

		MidiClip record(std::int64_t samples) { return record_passes(samples).front(); }

		std::vector<MidiClip> record_passes(std::int64_t samples)
		{
			for (std::int64_t block = 0; block < samples / BLOCK; ++block)
				for (int done = 0; done < BLOCK;) {
					const auto advanced = transport.advance(BLOCK - done);
					session.write(nullptr, 0, done, advanced.length, advanced.start, advanced.record_from, events[block]);
					done += advanced.length;
				}

			MidiTake take;
			RecordedMidiEvent event;

			while (session.midi_takes[0]->events.pop(event))
				take.add(event);

			return take.passes({session.start_sample, session.recorded, LATENCY, transport.loop()}, TEMPO, RATE);
		}

		RecordingSession session;
		Transport transport;
		std::map<std::int64_t, std::vector<MidiInputEvent>> events;
	};
}

TEST_CASE("recorded notes land where they were heard")
{
	Take take;
	take.transport.locate(4 * BEAT);
	take.transport.record();
	take.press(BEAT + LATENCY, C4);
	take.press(BEAT + LATENCY + 50, C4, OTHER_KEYBOARD);
	take.lift(2 * BEAT + LATENCY, C4);
	const auto clip = take.record(4 * BEAT + LATENCY);

	CHECK(clip.start == 4 * TICKS_PER_BEAT);
	CHECK(clip.length == 4 * TICKS_PER_BEAT);
	REQUIRE(clip.notes.size() == 1);
	CHECK(clip.notes[0].position == TICKS_PER_BEAT);
	CHECK(clip.notes[0].length == TICKS_PER_BEAT);
	CHECK(clip.notes[0].pitch == C4);
}

TEST_CASE("a note held at the end stops there, and one struck twice is two notes")
{
	Take take;
	take.transport.record();
	take.press(LATENCY, C4);
	take.press(BEAT + LATENCY, C4);
	const auto clip = take.record(4 * BEAT + LATENCY);

	REQUIRE(clip.notes.size() == 2);
	CHECK(clip.notes[0].length == TICKS_PER_BEAT);
	CHECK(clip.notes[1].length == 3 * TICKS_PER_BEAT);
}

TEST_CASE("a note just before the start lands on it, earlier ones in the count-in don't")
{
	Take take;
	take.transport.locate(8 * BEAT);
	take.transport.record(4 * BEAT);
	take.press(BEAT, E4);
	take.lift(5 * BEAT, E4);
	take.press(4 * BEAT + LATENCY - 1000, C4);
	take.lift(5 * BEAT + LATENCY, C4);
	const auto clip = take.record(8 * BEAT + LATENCY);

	CHECK(clip.start == 8 * TICKS_PER_BEAT);
	REQUIRE(clip.notes.size() == 1);
	CHECK(clip.notes[0].pitch == C4);
	CHECK(clip.notes[0].position == 0);
	CHECK(clip.notes[0].length == TICKS_PER_BEAT);
}

TEST_CASE("each pass of a loop is a clip and notes end with their pass")
{
	Take take;
	take.transport.set_loop({true, BEAT, 3 * BEAT});
	take.transport.locate(2 * BEAT);
	take.transport.record();
	take.press(BEAT / 2 + LATENCY, C4);
	take.lift(BEAT + BEAT / 2 + LATENCY, C4);
	take.press(2 * BEAT + LATENCY, E4);
	take.lift(2 * BEAT + BEAT / 2 + LATENCY, E4);
	const auto passes = take.record_passes(4 * BEAT + LATENCY);

	REQUIRE(passes.size() == 3);
	CHECK(passes[0].start == 2 * TICKS_PER_BEAT);
	CHECK(passes[0].length == TICKS_PER_BEAT);
	REQUIRE(passes[0].notes.size() == 1);
	CHECK(passes[0].notes[0].position == TICKS_PER_BEAT / 2);
	CHECK(passes[0].notes[0].length == TICKS_PER_BEAT / 2);
	CHECK(passes[1].start == TICKS_PER_BEAT);
	CHECK(passes[1].length == 2 * TICKS_PER_BEAT);
	REQUIRE(passes[1].notes.size() == 1);
	CHECK(passes[1].notes[0].position == TICKS_PER_BEAT);
	CHECK(passes[1].active);
	CHECK(passes[2].length == TICKS_PER_BEAT);
	CHECK(passes[2].notes.empty());
	CHECK(!passes[2].active);
}

TEST_CASE("a note just before the loop starts again opens the next pass")
{
	Take take;
	take.transport.set_loop({true, 0, 2 * BEAT});
	take.transport.record();
	take.press(2 * BEAT - 1000 + LATENCY, C4);
	take.lift(3 * BEAT + LATENCY, C4);
	take.press(4 * BEAT - 1000 + LATENCY, E4);
	take.lift(4 * BEAT - 500 + LATENCY, E4);
	const auto passes = take.record_passes(4 * BEAT + LATENCY);

	REQUIRE(passes.size() == 2);
	CHECK(passes[0].notes.empty());
	REQUIRE(passes[1].notes.size() == 2);
	CHECK(passes[1].notes[0].position == 0);
	CHECK(passes[1].notes[0].length == TICKS_PER_BEAT);
	CHECK(passes[1].notes[1].pitch == E4);
}

TEST_CASE("an unplugged keyboard ends its recorded notes")
{
	MidiTake take;
	const auto press = juce::MidiMessage::noteOn(1, C4, 1.0f);
	RecordedMidiEvent event{0, 3, {}};
	std::copy_n(press.getRawData(), 3, event.bytes.begin());
	take.add(event);
	take.add({BEAT, 0, {}});
	const auto clip = take.passes({0, 4 * BEAT, 0, {}}, TEMPO, RATE).front();
	REQUIRE(clip.notes.size() == 1);
	CHECK(clip.notes[0].length == TICKS_PER_BEAT);
}
