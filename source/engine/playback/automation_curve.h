#pragma once

#include <cstdint>
#include <vector>

struct AutomationPoint
{
	std::int64_t position = 0;
	float value = 0.0f;
	float bend = 0.0f;

	bool operator==(const AutomationPoint&) const = default;
};

struct AutomationCurve
{
	std::vector<AutomationPoint> points;

	bool is_empty() const { return points.empty(); }
	float value_at(std::int64_t position) const;
	bool operator==(const AutomationCurve&) const = default;
};

struct ParameterCurve
{
	int parameter = 0;
	AutomationCurve curve;
};

using ChainAutomation = std::vector<std::vector<ParameterCurve>>;
