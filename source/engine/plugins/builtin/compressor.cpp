#include "engine/plugins/builtin/compressor.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double SMOOTHING_SECONDS = 0.02;
	constexpr float DETECTOR_ATTACK_SECONDS = 0.00002f;
	constexpr float DETECTOR_RELEASE_SECONDS = 0.02f;
	constexpr float RELEASES_TO_REST = 6.0f;
	constexpr float PERCENT = 100.0f;
	constexpr float MILLISECONDS = 1000.0f;

	struct Curve
	{
		float threshold;
		float slope;
		float knee;

		float reduction_at(float level) const
		{
			const auto over = level - threshold;

			if (2.0f * over <= -knee)
				return 0.0f;

			if (2.0f * over >= knee)
				return slope * over;

			const auto into_knee = over + knee / 2.0f;
			return slope * into_knee * into_knee / (2.0f * knee);
		}
	};
}

Compressor::Compressor() : threshold(add_parameter({.key = "threshold", .name = "Threshold", .minimum = -60.0f, .maximum = 0.0f, .default_value = -18.0f, .unit = "dB"})), ratio(add_parameter({.key = "ratio", .name = "Ratio", .minimum = 1.0f, .maximum = 20.0f, .default_value = 4.0f, .unit = ": 1", .centre = 4.0f})), attack(add_parameter({.key = "attack", .name = "Attack", .minimum = 0.1f, .maximum = 200.0f, .default_value = 10.0f, .unit = "ms", .centre = 10.0f})), release(add_parameter({.key = "release", .name = "Release", .minimum = 10.0f, .maximum = 2000.0f, .default_value = 150.0f, .unit = "ms", .decimals = 0, .centre = 150.0f})), knee(add_parameter({.key = "knee", .name = "Knee", .maximum = 24.0f, .default_value = 6.0f, .unit = "dB"})), makeup(add_parameter({.key = "makeup", .name = "Makeup", .maximum = 24.0f, .unit = "dB"})), mix(add_parameter({.key = "mix", .name = "Mix", .maximum = PERCENT, .default_value = PERCENT, .unit = "%", .decimals = 0}))
{
}

int Compressor::tail_samples() const
{
	return (int) std::ceil(RELEASES_TO_REST * release.value() / MILLISECONDS * sample_rate);
}

void Compressor::prepare(const PluginProcessContext& context)
{
	sample_rate = context.sample_rate;
	detector.set_times(DETECTOR_ATTACK_SECONDS, DETECTOR_RELEASE_SECONDS, sample_rate);
	detector.reset();
	reduction.reset();
	makeup_gain.reset(sample_rate, SMOOTHING_SECONDS);
	wet_amount.reset(sample_rate, SMOOTHING_SECONDS);
	set_targets();
	makeup_gain.setCurrentAndTargetValue(makeup_gain.getTargetValue());
	wet_amount.setCurrentAndTargetValue(wet_amount.getTargetValue());
}

void Compressor::set_targets()
{
	reduction.set_times(attack.value() / MILLISECONDS, release.value() / MILLISECONDS, sample_rate);
	makeup_gain.setTargetValue(juce::Decibels::decibelsToGain(makeup.value()));
	wet_amount.setTargetValue(mix.value() / PERCENT);
}

void Compressor::process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead&)
{
	set_targets();
	const Curve curve{threshold.value(), 1.0f - 1.0f / ratio.value(), knee.value()};
	auto* left = buffer.getWritePointer(0);
	auto* right = buffer.getWritePointer(1);
	auto most_reduced = 0.0f;

	for (int index = 0; index < sample_count; ++index) {
		const auto level = detector.process(std::max(std::abs(left[index]), std::abs(right[index])));
		const auto reduced = reduction.process(curve.reduction_at(juce::Decibels::gainToDecibels(level)));
		most_reduced = std::max(most_reduced, reduced);

		const auto wet_gain = juce::Decibels::decibelsToGain(-reduced) * makeup_gain.getNextValue();
		const auto gain = 1.0f + wet_amount.getNextValue() * (wet_gain - 1.0f);
		left[index] *= gain;
		right[index] *= gain;
	}

	meter.measure(most_reduced);
}
