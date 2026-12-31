#include "engine/playback/automation_curve.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float BEND_OCTAVES = 4.0f;

	float bent(float progress, float bend)
	{
		return std::pow(progress, std::exp2(bend * BEND_OCTAVES));
	}
}

float AutomationCurve::value_at(std::int64_t position) const
{
	if (points.empty())
		return 0.0f;

	const auto next = std::ranges::upper_bound(points, position, {}, &AutomationPoint::position);

	if (next == points.begin())
		return next->value;

	const auto previous = next - 1;

	if (next == points.end())
		return previous->value;

	const auto progress = (float) ((double) (position - previous->position) / (double) (next->position - previous->position));
	return previous->value + (next->value - previous->value) * bent(progress, previous->bend);
}
