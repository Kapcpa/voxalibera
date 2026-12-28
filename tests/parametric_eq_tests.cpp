#include "engine/plugins/builtin/parametric_eq.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

namespace
{
	constexpr double SAMPLE_RATE = 48000.0;
	constexpr int BLOCK = 480;
	constexpr int SETTLE_BLOCKS = 50;
	constexpr int MEASURE_BLOCKS = 50;
	constexpr float PROBES[]{60.0f, 300.0f, 1000.0f, 5000.0f, 12000.0f};

	float measured_db(ParametricEq& eq, float frequency)
	{
		juce::AudioBuffer<float> buffer(2, BLOCK);
		double input_energy = 0.0;
		double output_energy = 0.0;

		for (int block = 0; block < SETTLE_BLOCKS + MEASURE_BLOCKS; ++block) {
			for (int index = 0; index < BLOCK; ++index) {
				const auto input = (float) std::sin(juce::MathConstants<double>::twoPi * frequency * (block * BLOCK + index) / SAMPLE_RATE);
				buffer.setSample(0, index, input);
				buffer.setSample(1, index, input);
				input_energy += block < SETTLE_BLOCKS ? 0.0 : (double) input * input;
			}

			eq.process(buffer, BLOCK, {});

			for (int index = 0; index < BLOCK && block >= SETTLE_BLOCKS; ++index)
				output_energy += std::pow((double) buffer.getSample(1, index), 2.0);
		}

		return (float) (10.0 * std::log10(output_energy / input_energy));
	}

	void check_sound_matches_curve(ParametricEq& eq)
	{
		for (const auto probe : PROBES) {
			auto drawn = 0.0f;

			for (size_t band = 0; band < eq.bands().size(); ++band)
				drawn += eq.band_response_db(band, probe);

			INFO(probe << " Hz");
			CHECK_THAT(measured_db(eq, probe), Catch::Matchers::WithinAbs(drawn, 0.1));
		}
	}
}

TEST_CASE("a parametric eq sounds like its curve while bands come, change and go")
{
	ParametricEq eq;
	eq.prepare({SAMPLE_RATE, BLOCK});
	check_sound_matches_curve(eq);

	const auto bell = eq.add_band(1000.0f, 9.0f);
	const auto cut = eq.add_band(100.0f, 0.0f);
	const auto shelf = eq.add_band(6000.0f, -6.0f);
	REQUIRE((bell && cut && shelf));
	eq.set_shape(*cut, EqShape::low_cut);
	eq.set_shape(*shelf, EqShape::high_shelf);
	check_sound_matches_curve(eq);

	eq.set_parameter(eq.bands()[*bell].frequency, 400.0f);
	eq.set_shape(*shelf, EqShape::high_cut);
	check_sound_matches_curve(eq);

	for (const auto band : {*bell, *cut, *shelf})
		eq.set_shape(band, EqShape::off);

	check_sound_matches_curve(eq);
	CHECK_THAT(measured_db(eq, 1000.0f), Catch::Matchers::WithinAbs(0.0, 0.001));
}

TEST_CASE("a parametric eq runs out of bands")
{
	ParametricEq eq;

	for (size_t band = 0; band < eq.bands().size(); ++band)
		CHECK(eq.add_band(1000.0f, 0.0f) == band);

	CHECK_FALSE(eq.add_band(1000.0f, 0.0f));
}
