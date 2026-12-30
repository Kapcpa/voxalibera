#pragma once

#include "core/app_context.h"

#include <map>
#include <tuple>

class PatternWaveforms
{
public:
	explicit PatternWaveforms(const AppContext& context) : context(context) {}

	const Peaks& get(const Track& rack, const PatternClip& clip, double rate);

private:
	using Part = std::tuple<int, std::int64_t, std::int64_t>;

	const AppContext& context;
	std::map<Part, Peaks> waveforms;
	int project_revision = -1;
	int peaks_revision = -1;
	double shown_rate = 0.0;
};
