#include "engine/playback/ramped_gain.h"

#include <juce_core/juce_core.h>

#include <utility>

GainSpan RampedGain::glide_to(float wanted, int sample_count)
{
	start_at(wanted);

	if (!juce::exactlyEqual(wanted, target)) {
		target = wanted;
		remaining = GLIDE_SAMPLES;
	}

	const auto from = current;

	if (sample_count >= remaining) {
		current = target;
		remaining = 0;
	} else {
		current += (target - current) * (float) sample_count / (float) remaining;
		remaining -= sample_count;
	}

	return {from, current};
}

GainSpan RampedGain::follow(float wanted)
{
	start_at(wanted);
	target = wanted;
	remaining = 0;
	return {std::exchange(current, wanted), wanted};
}

void RampedGain::start_at(float wanted)
{
	if (started)
		return;

	started = true;
	target = current = wanted;
}
