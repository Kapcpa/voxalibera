#include "engine/dsp/envelope.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float SHORTEST_SECONDS = 0.001f;
	constexpr float SILENT_LEVEL = 0.001f;

	float samples_in(float seconds, double sample_rate)
	{
		return std::max(seconds, SHORTEST_SECONDS) * (float) sample_rate;
	}

	float share_per_sample(float seconds, double sample_rate)
	{
		return 1.0f - std::pow(SILENT_LEVEL, 1.0f / samples_in(seconds, sample_rate));
	}
}

EnvelopeShape EnvelopeShape::make(float attack_seconds, float decay_seconds, float sustain, float release_seconds, double sample_rate)
{
	return {1.0f / samples_in(attack_seconds, sample_rate), share_per_sample(decay_seconds, sample_rate), sustain, share_per_sample(release_seconds, sample_rate)};
}

void Envelope::release()
{
	if (is_active())
		stage = Stage::release;
}

void Envelope::reset()
{
	stage = Stage::idle;
	level = 0.0f;
}

float Envelope::next(const EnvelopeShape& shape)
{
	switch (stage) {
		case Stage::idle:
			return 0.0f;
		case Stage::attack:
			level = std::min(1.0f, level + shape.attack_step);

			if (level >= 1.0f)
				stage = Stage::decay;

			break;
		case Stage::decay:
			level += (shape.sustain - level) * shape.decay_share;
			break;
		case Stage::release:
			level -= level * shape.release_share;

			if (level < SILENT_LEVEL)
				reset();

			break;
	}

	return level;
}
