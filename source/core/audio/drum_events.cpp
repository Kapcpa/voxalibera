#include "core/audio/drum_events.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr std::int64_t SWING_PAIR_TICKS = TICKS_PER_BEAT / 2;
	constexpr double SEMITONES_PER_OCTAVE = 12.0;
	constexpr double SHORTEST_DECAY_SECONDS = 0.02;
	constexpr double LONGEST_DECAY_SECONDS = 10.0;
	constexpr double DECAYED_LEVEL = 0.001;
	constexpr double MIN_STEP = 1.0 / PitchKernels::MAX_STEP;

	float decay_per_sample(float decay, double sample_rate)
	{
		if (decay >= 1.0f)
			return 1.0f;

		const auto seconds = SHORTEST_DECAY_SECONDS * std::pow(LONGEST_DECAY_SECONDS / SHORTEST_DECAY_SECONDS, (double) std::max(0.0f, decay));
		return (float) std::pow(DECAYED_LEVEL, 1.0 / (seconds * sample_rate));
	}

	DrumEvent hit_of(const Note& note, const DrumSample& sample, double sample_rate, double file_rate)
	{
		const auto pan = stereo_balance_gains(std::clamp(note.pan, -1.0f, 1.0f));
		const auto level = note.velocity * note.velocity;

		DrumEvent event;
		event.is_hit = true;
		event.step = std::clamp(file_rate / sample_rate * std::exp2((sample.tune + note.tune) / SEMITONES_PER_OCTAVE), MIN_STEP, PitchKernels::MAX_STEP);
		event.gains = {level * pan.left, level * pan.right};
		event.decay_per_sample = decay_per_sample(sample.decay + note.decay, sample_rate);
		return event;
	}

	bool chokes(const Track& rack, const DrumSample& sample, int pitch)
	{
		return sample.choke_group != DrumSample::NO_CHOKE && std::ranges::any_of(rack.sounds, [&](const Track& other) { return other.sample.pitch == pitch && other.sample.choke_group == sample.choke_group; });
	}
}

std::int64_t swung_position(std::int64_t position, float swing)
{
	const auto pair_start = position / SWING_PAIR_TICKS * SWING_PAIR_TICKS;
	const auto inside = (double) (position - pair_start) / SWING_PAIR_TICKS;
	const auto swung = inside < 0.5 ? inside * 2.0 * swing : swing + (inside - 0.5) * 2.0 * (1.0 - swing);
	return pair_start + std::llround(swung * SWING_PAIR_TICKS);
}

DrumEvent audition_of(const DrumSample& sample, double sample_rate, double file_rate)
{
	return hit_of({}, sample, sample_rate, file_rate);
}

std::vector<DrumEvent> drum_events(const Track& rack, const Track& sound, const Tempo& tempo, double sample_rate, double file_rate)
{
	return drum_events(rack, rack.pattern_clips, sound, tempo, sample_rate, file_rate);
}

std::vector<DrumEvent> drum_events(const Track& rack, std::span<const PatternClip> clips, const Track& sound, const Tempo& tempo, double sample_rate, double file_rate)
{
	std::vector<DrumEvent> events;

	const auto add_note = [&](const Note& note, std::int64_t tick) {
		const auto is_hit = note.pitch == sound.sample.pitch;

		if (!is_hit && !chokes(rack, sound.sample, note.pitch))
			return;

		auto event = is_hit ? hit_of(note, sound.sample, sample_rate, file_rate) : DrumEvent{};
		event.position = ticks_to_samples(tick, tempo, sample_rate);
		events.push_back(event);
	};

	for (const auto& clip : clips) {
		const auto pattern = std::ranges::find(rack.patterns, clip.pattern, &Pattern::id);

		if (pattern == rack.patterns.end() || pattern->length <= 0)
			continue;

		for (auto pass = clip.start - clip.offset; pass < clip.end(); pass += pattern->length)
			for (const auto& note : pattern->notes)
				if (const auto tick = pass + note.position; note.position < pattern->length && tick >= clip.start && tick < clip.end())
					add_note(note, pass + swung_position(note.position, pattern->swing));
	}

	std::ranges::stable_sort(events, [](const DrumEvent& first, const DrumEvent& second) { return first.position != second.position ? first.position < second.position : first.is_hit < second.is_hit; });
	return events;
}
