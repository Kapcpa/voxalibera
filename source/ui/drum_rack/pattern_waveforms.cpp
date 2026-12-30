#include "ui/drum_rack/pattern_waveforms.h"

#include "core/drum_rack/pattern_peaks.h"

const Peaks& PatternWaveforms::get(const Track& rack, const PatternClip& clip, double rate)
{
	if (project_revision != context.project.revision || peaks_revision != context.peaks.revision || !juce::exactlyEqual(shown_rate, rate)) {
		waveforms.clear();
		project_revision = context.project.revision;
		peaks_revision = context.peaks.revision;
		shown_rate = rate;
	}

	const Part part{clip.pattern.value, clip.offset, clip.length};
	const auto found = waveforms.find(part);

	if (found != waveforms.end())
		return found->second;

	return waveforms.emplace(part, pattern_peaks(rack, clip, context.project.tempo, rate, context.peaks)).first->second;
}
