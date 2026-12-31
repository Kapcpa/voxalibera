#include "core/drum_rack/pattern_peaks.h"

#include "core/audio/drum_events.h"
#include "engine/levels.h"
#include "engine/recording_session.h"

#include <algorithm>
#include <cmath>
#include <span>

namespace
{
	constexpr int CHANNELS = 2;
	constexpr int STEP = RecordingTake::SAMPLES_PER_PEAK;

	float sample_peak(const Peaks& sample, int channel, double from, double to)
	{
		const auto& levels = sample.channels[std::min((size_t) channel, sample.channels.size() - 1)];
		const auto first = (size_t) (from / sample.samples_per_peak);
		const auto last = std::min(levels.size(), (size_t) (to / sample.samples_per_peak) + 1);
		return first < last ? *std::max_element(levels.begin() + (std::ptrdiff_t) first, levels.begin() + (std::ptrdiff_t) last) : 0.0f;
	}

	void add_hit(Peaks& result, const Peaks& sample, const DrumEvent& hit, std::int64_t end, float volume)
	{
		const auto sample_length = (double) sample.channels.front().size() * sample.samples_per_peak;

		for (auto start = hit.position; start < end; start += STEP) {
			const auto elapsed = (double) (start - hit.position);

			if (elapsed * hit.step >= sample_length)
				return;

			const auto level = volume * std::pow(hit.decay_per_sample, (float) elapsed);

			for (int channel = 0; channel < CHANNELS; ++channel) {
				auto& shown = result.channels[(size_t) channel][(size_t) (start / STEP)];
				const auto gain = channel == 0 ? hit.gains.left : hit.gains.right;
				shown = std::max(shown, level * gain * sample_peak(sample, channel, elapsed * hit.step, (elapsed + STEP) * hit.step));
			}
		}
	}
}

Peaks pattern_peaks(const Track& rack, PatternClip clip, const Tempo& tempo, double rate, const PeakStore& samples)
{
	clip.start = 0;
	const auto length = ticks_to_samples(clip.length, tempo, rate);
	Peaks result{STEP, std::vector<std::vector<float>>(CHANNELS, std::vector<float>((size_t) (length / STEP + 1))), rate};

	for (const auto& sound : rack.sounds) {
		const auto* sample = samples.find(sound.sample.file);

		if (sample == nullptr || sample->channels.empty())
			continue;

		const auto events = drum_events(rack, std::span(&clip, 1), sound, tempo, rate, sample->sample_rate);

		for (size_t index = 0; index < events.size(); ++index)
			if (events[index].is_hit)
				add_hit(result, *sample, events[index], index + 1 < events.size() ? std::min(length, events[index + 1].position) : length, fader_gain(sound.volume_db));
	}

	return result;
}
