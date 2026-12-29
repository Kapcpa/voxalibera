#include "engine/plugins/builtin/compressor.h"
#include "engine/plugins/plugin_chain.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace
{
	constexpr double SAMPLE_RATE = 48000.0;
	constexpr int BLOCK = 480;
	constexpr int BLOCKS_PER_SECOND = 100;
	constexpr float FREQUENCY = 1000.0f;

	void set(Compressor& compressor, const juce::String& key, float value)
	{
		for (const auto& parameter : compressor.parameters())
			if (parameter->info.key == key)
				compressor.set_parameter(*parameter, value);
	}

	std::shared_ptr<Compressor> hard_knee_compressor()
	{
		auto compressor = std::make_shared<Compressor>();
		set(*compressor, "threshold", -20.0f);
		set(*compressor, "ratio", 4.0f);
		set(*compressor, "knee", 0.0f);
		compressor->prepare({SAMPLE_RATE, BLOCK});
		return compressor;
	}

	float gain_after(PluginChain& chain, float level_db, int blocks)
	{
		const auto amplitude = juce::Decibels::decibelsToGain(level_db, -200.0f);
		juce::AudioBuffer<float> buffer(2, BLOCK);

		for (int block = 0; block < blocks; ++block) {
			for (int index = 0; index < BLOCK; ++index) {
				const auto sample = amplitude * std::sin(juce::MathConstants<float>::twoPi * FREQUENCY * (float) index / (float) SAMPLE_RATE);
				buffer.setSample(0, index, sample);
				buffer.setSample(1, index, 0.5f * sample);
			}

			chain.process(buffer, BLOCK, {});
		}

		CHECK(buffer.getMagnitude(1, 0, BLOCK) == Catch::Approx(0.5f * buffer.getMagnitude(0, 0, BLOCK)));
		return juce::Decibels::gainToDecibels(buffer.getMagnitude(0, 0, BLOCK), -200.0f) - level_db;
	}
}

TEST_CASE("a compressor follows its ratio above the threshold and leaves the rest alone")
{
	const auto compressor = hard_knee_compressor();
	PluginChain chain({{compressor, false}});
	CHECK(gain_after(chain, -30.0f, BLOCKS_PER_SECOND) == Catch::Approx(0.0f).margin(0.01));
	CHECK(gain_after(chain, 0.0f, BLOCKS_PER_SECOND) == Catch::Approx(-15.0f).margin(0.5));
	CHECK(compressor->reduction_meter()->take_peak() == Catch::Approx(15.0f).margin(0.5));

	set(*compressor, "makeup", 10.0f);
	CHECK(gain_after(chain, 0.0f, BLOCKS_PER_SECOND) == Catch::Approx(-5.0f).margin(0.5));

	set(*compressor, "mix", 0.0f);
	CHECK(gain_after(chain, 0.0f, BLOCKS_PER_SECOND) == Catch::Approx(0.0f).margin(0.01));
}

TEST_CASE("a compressor lets go during silence")
{
	const auto compressor = hard_knee_compressor();
	PluginChain chain({{compressor, false}});
	gain_after(chain, 0.0f, BLOCKS_PER_SECOND);

	juce::AudioBuffer<float> silence(2, BLOCK);

	for (int block = 0; block < 2 * BLOCKS_PER_SECOND; ++block) {
		silence.clear();
		chain.process(silence, BLOCK, {});
	}

	CHECK(gain_after(chain, -30.0f, 1) == Catch::Approx(0.0f).margin(0.1));
}
