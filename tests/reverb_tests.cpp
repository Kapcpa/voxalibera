#include "engine/plugins/builtin/reverb.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

namespace
{
	constexpr double SAMPLE_RATE = 48000.0;
	constexpr int BLOCK = 480;
	constexpr int BLOCKS_PER_SECOND = 100;

	void set(Reverb& reverb, const juce::String& key, float value)
	{
		for (const auto& parameter : reverb.parameters())
			if (parameter->info.key == key)
				reverb.set_parameter(*parameter, value);
	}

	double energy(const juce::AudioBuffer<float>& buffer)
	{
		return std::pow((double) buffer.getRMSLevel(0, 0, BLOCK), 2.0) + std::pow((double) buffer.getRMSLevel(1, 0, BLOCK), 2.0);
	}

	void fill_with_noise(juce::AudioBuffer<float>& buffer, juce::Random& random)
	{
		for (int channel = 0; channel < 2; ++channel)
			for (int index = 0; index < BLOCK; ++index)
				buffer.setSample(channel, index, 0.5f * (random.nextFloat() - 0.5f));
	}

	double energy_of_next(Reverb& reverb, int blocks)
	{
		juce::AudioBuffer<float> buffer(2, BLOCK);
		double total = 0.0;

		for (int block = 0; block < blocks; ++block) {
			buffer.clear();
			reverb.process(buffer, BLOCK, {});
			total += energy(buffer);
		}

		return total;
	}
}

TEST_CASE("a reverb rings for as long as its decay says")
{
	for (const auto size : {0.0f, 50.0f, 100.0f})
		for (const auto decay : {0.5f, 2.0f, 6.0f}) {
			INFO("size " << size << " decay " << decay);
			Reverb reverb;
			set(reverb, "size", size);
			set(reverb, "decay", decay);
			set(reverb, "damping", 20000.0f);
			reverb.prepare({SAMPLE_RATE, BLOCK});

			juce::Random random(1);
			juce::AudioBuffer<float> buffer(2, BLOCK);

			for (int block = 0; block < BLOCKS_PER_SECOND; ++block) {
				fill_with_noise(buffer, random);
				reverb.process(buffer, BLOCK, {});
			}

			const auto third = (int) (decay / 3.0f * BLOCKS_PER_SECOND);
			energy_of_next(reverb, third / 2);
			const auto earlier = energy_of_next(reverb, third);
			const auto later = energy_of_next(reverb, third);
			CHECK_THAT(10.0 * std::log10(earlier / later), Catch::Matchers::WithinAbs(20.0, 4.0));
		}
}

TEST_CASE("a reverb falls silent within its tail")
{
	Reverb reverb;
	reverb.prepare({SAMPLE_RATE, BLOCK});
	juce::AudioBuffer<float> buffer(2, BLOCK);
	juce::Random random(1);
	fill_with_noise(buffer, random);
	reverb.process(buffer, BLOCK, {});

	energy_of_next(reverb, reverb.tail_samples() / BLOCK);
	CHECK(energy_of_next(reverb, 1) < 1.0e-10);
}

TEST_CASE("a reverb at no mix leaves the sound untouched")
{
	Reverb reverb;
	set(reverb, "mix", 0.0f);
	reverb.prepare({SAMPLE_RATE, BLOCK});
	juce::AudioBuffer<float> buffer(2, BLOCK);
	juce::Random random(1);
	fill_with_noise(buffer, random);
	const auto original = buffer;
	reverb.process(buffer, BLOCK, {});

	for (int index = 0; index < BLOCK; ++index)
		REQUIRE_THAT(buffer.getSample(1, index), Catch::Matchers::WithinAbs(original.getSample(1, index), 1.0e-7));
}
