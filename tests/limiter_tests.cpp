#include "engine/plugins/builtin/limiter.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace
{
	constexpr double SAMPLE_RATE = 48000.0;
	constexpr int BLOCK = 480;
	constexpr int SECOND = 48000;

	void set(Limiter& limiter, const juce::String& key, float value)
	{
		for (const auto& parameter : limiter.parameters())
			if (parameter->info.key == key)
				limiter.set_parameter(*parameter, value);
	}

	juce::AudioBuffer<float> sine(float amplitude)
	{
		juce::AudioBuffer<float> sound(2, SECOND);

		for (int index = 0; index < SECOND; ++index) {
			const auto sample = amplitude * std::sin(juce::MathConstants<float>::twoPi * 100.0f * (float) index / (float) SAMPLE_RATE);
			sound.setSample(0, index, sample);
			sound.setSample(1, index, 0.5f * sample);
		}

		return sound;
	}

	juce::AudioBuffer<float> limited(Limiter& limiter, const juce::AudioBuffer<float>& sound)
	{
		limiter.prepare({SAMPLE_RATE, BLOCK});
		juce::AudioBuffer<float> result(sound);

		for (int start = 0; start < SECOND; start += BLOCK) {
			float* channels[]{result.getWritePointer(0, start), result.getWritePointer(1, start)};
			juce::AudioBuffer<float> block(channels, 2, BLOCK);
			limiter.process(block, BLOCK, {});
		}

		return result;
	}
}

TEST_CASE("a limiter only delays what fits under its ceiling")
{
	Limiter limiter;
	const auto sound = sine(0.5f);
	const auto result = limited(limiter, sound);
	const auto latency = limiter.latency_samples();
	auto difference = 0.0f;

	for (int index = latency; index < SECOND; ++index)
		difference = std::max(difference, std::abs(result.getSample(0, index) - sound.getSample(0, index - latency)));

	CHECK(latency > 0);
	CHECK(difference < 1.0e-6f);
}

TEST_CASE("a limiter turns down before a peak instead of clipping it")
{
	Limiter limiter;
	set(limiter, "ceiling", -6.0f);
	auto sound = sine(0.4f);
	constexpr int PEAK = SECOND / 2 + 120;
	sound.setSample(0, PEAK, 4.0f);
	const auto result = limited(limiter, sound);
	const auto latency = limiter.latency_samples();
	const auto ceiling = juce::Decibels::decibelsToGain(-6.0f);

	CHECK(result.getMagnitude(0, SECOND) <= ceiling);
	CHECK(result.getSample(0, PEAK + latency) == Catch::Approx(ceiling).margin(0.001));

	const auto before = PEAK - 1;
	const auto gain = result.getSample(0, before + latency) / sound.getSample(0, before);
	CHECK(gain == Catch::Approx(ceiling / 4.0f).margin(0.01));
	CHECK(result.getSample(1, before + latency) == Catch::Approx(0.5f * result.getSample(0, before + latency)));
}

TEST_CASE("a limiter holds its ceiling when driven hard")
{
	Limiter limiter;
	set(limiter, "input", 24.0f);
	const auto result = limited(limiter, sine(1.0f));
	const auto ceiling = juce::Decibels::decibelsToGain(-1.0f);
	CHECK(result.getMagnitude(0, SECOND) <= ceiling);
	CHECK(result.getMagnitude(SECOND / 2, SECOND / 2) > 0.9f * ceiling);
	CHECK(limiter.reduction_meter()->take_peak() == Catch::Approx(25.0f).margin(0.5));
}
