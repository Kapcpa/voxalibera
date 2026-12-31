#include "engine/playback/midi_queue.h"
#include "engine/playback/mix_renderer.h"
#include "engine/plugins/builtin/synth.h"
#include "platform/alsa_midi.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double RATE = 48000.0;
	constexpr int BLOCK = 480;
	constexpr double BLOCK_MILLISECONDS = 10.0;
	constexpr int KEYBOARD = 1;
	constexpr int OTHER_KEYBOARD = 2;
	constexpr int A4 = 69;
	constexpr float SILENCE = 1.0e-5f;

	const auto PRESS = juce::MidiMessage::noteOn(1, A4, 1.0f);
	const auto LIFT = juce::MidiMessage::noteOff(1, A4);

	struct Stage
	{
		Stage()
		{
			synth->prepare({RATE, MixRenderer::CHUNK_SAMPLES});
			synth->set_parameter(*synth->parameters()[(size_t) synth->parameter_index("release")], 5.0f);
			TrackPlayback track;
			track.channels = 2;
			track.midi_source = KEYBOARD;
			track.plugins = std::make_shared<PluginChain>(std::vector<PluginChain::Slot>{{synth, false, 1, true}});
			snapshot.tracks.push_back(track);
		}

		void play(int source, const juce::MidiMessage& message, double milliseconds_ago = 0.0) { queue.push(source, message, now - milliseconds_ago); }

		int first_sound(Transport::Block block = {})
		{
			std::vector<float> left(BLOCK), right(BLOCK);
			float* outputs[]{left.data(), right.data()};
			renderer.render(snapshot, {nullptr, 0, queue.take(now, BLOCK, RATE)}, outputs, 2, BLOCK, block);
			now += BLOCK_MILLISECONDS;
			const auto heard = std::ranges::find_if(left, [](float sample) { return std::abs(sample) > SILENCE; });
			return heard == left.end() ? BLOCK : (int) (heard - left.begin());
		}

		bool is_silent_soon()
		{
			for (int block = 0; block < 10; ++block)
				first_sound();

			return first_sound() == BLOCK;
		}

		std::shared_ptr<Synth> synth = std::make_shared<Synth>();
		EngineSnapshot snapshot;
		MixRenderer renderer;
		MidiQueue queue;
		double now = 1000.0;
	};
}

TEST_CASE("a key sounds one block after it was pressed, to the sample")
{
	Stage stage;
	stage.play(KEYBOARD, PRESS, 7.5);
	const auto start = stage.first_sound();
	CHECK(start >= 120);
	CHECK(start < 124);
}

TEST_CASE("a track hears only its own MIDI input")
{
	Stage stage;
	stage.play(OTHER_KEYBOARD, PRESS);
	CHECK(stage.is_silent_soon());

	stage.snapshot.tracks[0].midi_source = ALL_MIDI_SOURCES;
	stage.play(OTHER_KEYBOARD, PRESS);
	stage.first_sound();
	CHECK_FALSE(stage.is_silent_soon());
}

TEST_CASE("no key hangs when its note off can't arrive")
{
	Stage stage;
	stage.play(KEYBOARD, juce::MidiMessage::controllerEvent(1, 64, 127));
	stage.play(KEYBOARD, PRESS);
	stage.first_sound({.playing = true});
	REQUIRE(stage.first_sound({.playing = true}) < BLOCK);

	SECTION("stop")
	{
		stage.first_sound();
	}

	SECTION("locate")
	{
		stage.first_sound({.playing = true, .jumped = true});

		for (int block = 0; block < 10; ++block)
			stage.first_sound({.playing = true});

		CHECK(stage.first_sound({.playing = true}) == BLOCK);
	}

	SECTION("disarm")
	{
		stage.snapshot.tracks[0].midi_source = NO_MIDI_SOURCE;
	}

	SECTION("unplugged keyboard")
	{
		stage.queue.release_keys(KEYBOARD, stage.now);
	}

	SECTION("rebuilt chain")
	{
		stage.snapshot.tracks[0].plugins = std::make_shared<PluginChain>(stage.snapshot.tracks[0].plugins->slots());
	}

	SECTION("too many events at once")
	{
		for (size_t event = 0; event <= MidiQueue::CAPACITY; ++event)
			stage.play(KEYBOARD, PRESS);

		CHECK(stage.queue.dropped > 0);
	}

	CHECK(stage.is_silent_soon());
}

TEST_CASE("keys keep sounding while playback starts and the loop wraps")
{
	Stage stage;
	stage.play(KEYBOARD, PRESS);
	stage.first_sound();

	for (int block = 0; block < 20; ++block)
		CHECK(stage.first_sound({.playing = true, .start = block % 2 * BLOCK}) < BLOCK);
}

TEST_CASE("the queue takes notes and controllers, not clock or system exclusive")
{
	MidiQueue queue;
	CHECK(queue.push(KEYBOARD, PRESS, 0.0));
	CHECK(queue.push(KEYBOARD, juce::MidiMessage::pitchWheel(1, 0), 0.0));
	CHECK_FALSE(queue.push(KEYBOARD, juce::MidiMessage::midiClock(), 0.0));
	const juce::uint8 data[]{1, 2, 3, 4};
	CHECK_FALSE(queue.push(KEYBOARD, juce::MidiMessage::createSysExMessage(data, 4), 0.0));
	CHECK(queue.take(0.0, BLOCK, RATE).size() == 2);
	CHECK(queue.dropped == 0);
}

TEST_CASE("a MIDI input is named after its device, not only its port")
{
	CHECK(full_midi_name("VMPK Output", "out") == "VMPK Output: out");
	CHECK(full_midi_name("Keystation 49", "Keystation 49 MIDI 1") == "Keystation 49 MIDI 1");
	CHECK(full_midi_name("", "out") == "out");
}
