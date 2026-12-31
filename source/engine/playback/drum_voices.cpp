#include "engine/playback/drum_voices.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr int LEFT = 0;
	constexpr int RIGHT = 1;
	constexpr int END_FADE_SAMPLES = 64;
	constexpr int PIECE_SAMPLES = 256;
	constexpr double KERNELS_PER_OCTAVE = 4.0;
	constexpr float SILENT_LEVEL = 1.0e-4f;
}

SampleData::SampleData(const juce::AudioBuffer<float>& audio, double sample_rate) : padded(audio.getNumChannels(), audio.getNumSamples() + 2 * PADDING), length(audio.getNumSamples()), rate(sample_rate)
{
	const auto fade = std::min(END_FADE_SAMPLES, length);
	padded.clear();

	for (int channel = 0; channel < audio.getNumChannels(); ++channel)
		padded.copyFrom(channel, PADDING, audio, channel, 0, length);

	padded.applyGainRamp(PADDING + length - fade, fade, 1.0f, 0.0f);
}

PitchKernels::PitchKernels(int taps)
{
	const auto count = (int) std::ceil(std::log2(MAX_STEP) * KERNELS_PER_OCTAVE);

	for (int index = 0; index <= count; ++index)
		kernels.emplace_back(std::exp2(index / KERNELS_PER_OCTAVE), taps);
}

const ResamplingKernel& PitchKernels::for_step(double step) const
{
	const auto found = std::ranges::find_if(kernels, [step](const ResamplingKernel& kernel) { return kernel.step() >= step; });
	return found != kernels.end() ? *found : kernels.back();
}

DrumVoices::DrumVoices(std::shared_ptr<const SampleData> sample_data, std::shared_ptr<const PitchKernels> pitch_kernels) : sample(std::move(sample_data)), kernels(std::move(pitch_kernels))
{
}

void DrumVoices::render(std::span<const DrumEvent> events, std::int64_t position, juce::AudioBuffer<float>& target, int offset, int count)
{
	auto event = std::ranges::lower_bound(events, position, {}, &DrumEvent::position);
	int done = 0;

	for (; event != events.end() && event->position < position + count; ++event) {
		const auto until = (int) (event->position - position);
		ring(target, offset + done, until - done);
		done = until;
		strike(*event);
	}

	ring(target, offset + done, count - done);
}

void DrumVoices::ring(juce::AudioBuffer<float>& target, int offset, int count)
{
	for (auto& voice : voices)
		for (int done = 0; done < count && voice.active; done += PIECE_SAMPLES)
			add_voice(voice, target, offset + done, std::min(PIECE_SAMPLES, count - done));
}

void DrumVoices::cut()
{
	for (auto& voice : voices)
		if (voice.active && voice.cut_remaining == 0)
			voice.cut_remaining = CUT_SAMPLES;
}

void DrumVoices::strike(const DrumEvent& event)
{
	cut();

	if (event.is_hit)
		hit(event);
}

void DrumVoices::hit(const DrumEvent& event)
{
	voices[next_voice] = {true, 0.0, event.step, event.gains, 1.0f, event.decay_per_sample, 0};
	next_voice = (next_voice + 1) % VOICES;
}

void DrumVoices::add_voice(Voice& voice, juce::AudioBuffer<float>& target, int offset, int count) const
{
	std::array<std::array<float, PIECE_SAMPLES>, 2> audio;
	const auto left_in_sample = (int) std::min((double) count, std::ceil((sample->length - voice.position) / voice.step));
	const auto is_cut = voice.cut_remaining > 0;
	const auto audible = is_cut ? std::min(left_in_sample, voice.cut_remaining) : left_in_sample;

	for (const auto channel : {LEFT, RIGHT})
		read(voice, channel, audio[(size_t) channel].data(), audible);

	auto* left = target.getWritePointer(LEFT, offset);
	auto* right = target.getWritePointer(RIGHT, offset);

	for (int index = 0; index < audible; ++index) {
		const auto cut_gain = is_cut ? (float) voice.cut_remaining-- / CUT_SAMPLES : 1.0f;
		left[index] += audio[LEFT][(size_t) index] * voice.gains.left * voice.level * cut_gain;
		right[index] += audio[RIGHT][(size_t) index] * voice.gains.right * voice.level * cut_gain;
		voice.level *= voice.decay_per_sample;
	}

	voice.position += audible * voice.step;
	voice.active = (!is_cut || voice.cut_remaining > 0) && voice.position < sample->length && voice.level > SILENT_LEVEL;
}

void DrumVoices::read(const Voice& voice, int channel, float* destination, int count) const
{
	const auto* source = sample->channel(channel);

	if (juce::exactlyEqual(voice.step, 1.0))
		std::copy_n(source + (std::ptrdiff_t) voice.position, count, destination);
	else
		kernels->for_step(voice.step).render(source, voice.position, voice.step, count, destination);
}
