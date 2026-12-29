#include "engine/plugins/builtin/delay.h"

#include <catch2/catch_test_macros.hpp>

namespace
{
	constexpr double SAMPLE_RATE = 48000.0;
	constexpr int BLOCK = 480;
	constexpr int SECOND = 48000;
	constexpr int SPREAD = 60;

	void set(Delay& delay, const juce::String& key, float value)
	{
		for (const auto& parameter : delay.parameters())
			if (parameter->info.key == key)
				delay.set_parameter(*parameter, value);
	}

	juce::AudioBuffer<float> echoes_of_a_click(Delay& delay, double quarter_notes_per_minute)
	{
		delay.prepare({SAMPLE_RATE, BLOCK});
		juce::AudioBuffer<float> sound(2, 3 * SECOND);
		sound.clear();
		sound.setSample(0, 0, 1.0f);
		sound.setSample(1, 0, 1.0f);
		PluginPlayhead playhead;
		playhead.tempo.quarter_notes_per_minute = quarter_notes_per_minute;

		for (int start = 0; start < sound.getNumSamples(); start += BLOCK) {
			float* channels[]{sound.getWritePointer(0, start), sound.getWritePointer(1, start)};
			juce::AudioBuffer<float> block(channels, 2, BLOCK);
			delay.process(block, BLOCK, playhead);
		}

		return sound;
	}

	bool sounds_at(const juce::AudioBuffer<float>& sound, int channel, int sample)
	{
		return sound.getMagnitude(channel, sample, SPREAD) > 0.05f && sound.getMagnitude(channel, sample - SPREAD, SPREAD - 1) < 1.0e-3f;
	}
}

TEST_CASE("delay echoes follow the tempo, or their own time")
{
	Delay delay;
	const auto at_tempo = echoes_of_a_click(delay, 60.0);
	CHECK(sounds_at(at_tempo, 0, SECOND));
	CHECK(sounds_at(at_tempo, 1, 2 * SECOND));

	set(delay, "note", 0.0f);
	set(delay, "time", 250.0f);
	const auto free = echoes_of_a_click(delay, 60.0);
	CHECK(sounds_at(free, 0, SECOND / 4));
	CHECK(sounds_at(free, 1, SECOND / 2));
}

TEST_CASE("a ping-pong delay starts left and swaps sides")
{
	Delay delay;
	set(delay, "ping-pong", 1.0f);
	const auto sound = echoes_of_a_click(delay, 60.0);
	CHECK(sounds_at(sound, 0, SECOND));
	CHECK(sound.getMagnitude(1, SECOND, SPREAD) < 1.0e-6f);
	CHECK(sounds_at(sound, 1, 2 * SECOND));
	CHECK(sound.getMagnitude(0, 2 * SECOND, SPREAD) < 1.0e-3f);
}
