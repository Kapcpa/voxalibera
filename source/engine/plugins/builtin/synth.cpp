#include "engine/plugins/builtin/synth.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float PERCENT = 100.0f;
	constexpr float MILLISECONDS = 1000.0f;
	constexpr double SMOOTHING_SECONDS = 0.02;
	constexpr float VOICE_LEVEL = 0.25f;
	constexpr float BEND_RANGE_SEMITONES = 2.0f;
	constexpr float BEND_CENTRE = 8192.0f;
	constexpr float SEMITONES_PER_OCTAVE = 12.0f;
	constexpr float CONCERT_PITCH_HERTZ = 440.0f;
	constexpr float CONCERT_PITCH = 69.0f;
	constexpr float HIGHEST_CUTOFF_SHARE = 0.45f;
	constexpr float FILTER_Q = 0.707f;
	constexpr int LONGEST_MESSAGE = 3;
	constexpr size_t RESERVED_BYTES = 16384;
	const juce::StringArray WAVE_CHOICES{"Sine", "Triangle", "Saw", "Square"};

	enum class Wave
	{
		sine,
		triangle,
		saw,
		square
	};

	float smooth_corner(float phase, float step)
	{
		if (phase < step) {
			const auto distance = phase / step;
			return distance + distance - distance * distance - 1.0f;
		}

		if (phase > 1.0f - step) {
			const auto distance = (phase - 1.0f) / step;
			return distance * distance + distance + distance + 1.0f;
		}

		return 0.0f;
	}

	float half_turn(float phase)
	{
		return phase < 0.5f ? phase + 0.5f : phase - 0.5f;
	}

	float wave_at(Wave wave, float phase, float step)
	{
		switch (wave) {
			case Wave::sine:
				return std::sin(juce::MathConstants<float>::twoPi * phase);
			case Wave::triangle:
				return 1.0f - 4.0f * std::abs(phase - 0.5f);
			case Wave::saw:
				return 2.0f * phase - 1.0f - smooth_corner(phase, step);
			case Wave::square:
				return (phase < 0.5f ? 1.0f : -1.0f) + smooth_corner(phase, step) - smooth_corner(half_turn(phase), step);
		}

		return 0.0f;
	}
}

Synth::Synth() : wave(add_parameter({.key = "wave", .name = "Wave", .default_value = 2.0f, .choices = WAVE_CHOICES})), attack(add_parameter({.key = "attack", .name = "Attack", .minimum = 1.0f, .maximum = 5000.0f, .default_value = 5.0f, .unit = "ms", .decimals = 0, .centre = 200.0f})), decay(add_parameter({.key = "decay", .name = "Decay", .minimum = 1.0f, .maximum = 5000.0f, .default_value = 400.0f, .unit = "ms", .decimals = 0, .centre = 400.0f})), sustain(add_parameter({.key = "sustain", .name = "Sustain", .maximum = PERCENT, .default_value = 70.0f, .unit = "%", .decimals = 0})), release(add_parameter({.key = "release", .name = "Release", .minimum = 1.0f, .maximum = 5000.0f, .default_value = 250.0f, .unit = "ms", .decimals = 0, .centre = 400.0f})), cutoff(add_parameter({.key = "cutoff", .name = "Cutoff", .minimum = 40.0f, .maximum = 20000.0f, .default_value = 6000.0f, .unit = "Hz", .decimals = 0, .centre = 1200.0f})), volume(add_parameter({.key = "volume", .name = "Volume", .minimum = -36.0f, .maximum = 6.0f, .unit = "dB"}))
{
	pending.ensureSize(RESERVED_BYTES);
}

void Synth::prepare(const PluginProcessContext& context)
{
	sample_rate = context.sample_rate;
	silence();
	filter.reset();
	cutoff_hertz.reset(sample_rate, SMOOTHING_SECONDS);
	gain.reset(sample_rate, SMOOTHING_SECONDS);
	cutoff_hertz.setCurrentAndTargetValue(cutoff.value());
	gain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(volume.value()));
	update_filter();
}

int Synth::tail_samples() const
{
	return (int) std::ceil(release.value() / MILLISECONDS * (float) sample_rate);
}

void Synth::receive(const juce::MidiBuffer& events, int first_sample, int sample_count)
{
	pending.addEvents(events, first_sample, sample_count, -first_sample);
}

void Synth::process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead&)
{
	auto* output = buffer.getWritePointer(0);
	int position = 0;
	juce::FloatVectorOperations::clear(output, sample_count);

	for (const auto& event : pending) {
		const auto reached = std::clamp(event.samplePosition, position, sample_count);
		render(output + position, reached - position);
		position = reached;

		if (const auto bend = VoiceBend::parse(event.data, event.numBytes))
			bend_voice(*bend);
		else if (event.numBytes <= LONGEST_MESSAGE)
			handle(event.getMessage());
	}

	render(output + position, sample_count - position);
	pending.clear();
	apply_tone(output, sample_count);
	buffer.copyFrom(1, 0, buffer, 0, 0, sample_count);
}

void Synth::handle(const juce::MidiMessage& message)
{
	if (message.isNoteOn())
		start_note(message.getNoteNumber(), message.getFloatVelocity());
	else if (message.isNoteOff())
		end_note(message.getNoteNumber());
	else if (message.isPitchWheel())
		bend_semitones = ((float) message.getPitchWheelValue() - BEND_CENTRE) / BEND_CENTRE * BEND_RANGE_SEMITONES;
	else if (message.isSustainPedalOn())
		pedal_down = true;
	else if (message.isSustainPedalOff())
		release_pedal();
	else if (message.isAllNotesOff())
		end_all();
	else if (message.isAllSoundOff())
		silence();
}

Synth::Voice& Synth::voice_for(int pitch)
{
	const auto same = std::ranges::find_if(voices, [pitch](const Voice& voice) { return voice.envelope.is_active() && voice.pitch == pitch; });

	if (same != voices.end())
		return *same;

	const auto cost = [](const Voice& voice) { return std::tuple(voice.envelope.is_active(), !voice.envelope.is_releasing(), voice.started); };
	return *std::ranges::min_element(voices, {}, cost);
}

void Synth::start_note(int pitch, float velocity)
{
	auto& voice = voice_for(pitch);

	if (!voice.envelope.is_active())
		voice.phase = 0.0f;

	voice.pitch = pitch;
	voice.velocity = velocity;
	voice.bend_semitones = 0.0f;
	voice.key_down = true;
	voice.started = ++notes_started;
	voice.envelope.start();
}

void Synth::bend_voice(const VoiceBend& bend)
{
	for (auto& voice : voices)
		if (voice.pitch == bend.pitch && voice.key_down)
			voice.bend_semitones = (float) bend.steps / VoiceBend::STEPS_PER_SEMITONE;
}

void Synth::end_note(int pitch)
{
	for (auto& voice : voices) {
		if (voice.pitch != pitch || !voice.key_down)
			continue;

		voice.key_down = false;

		if (!pedal_down)
			voice.envelope.release();
	}
}

void Synth::release_pedal()
{
	pedal_down = false;

	for (auto& voice : voices)
		if (!voice.key_down)
			voice.envelope.release();
}

void Synth::end_all()
{
	for (auto& voice : voices)
		voice.key_down = false;

	release_pedal();
}

void Synth::silence()
{
	end_all();
	bend_semitones = 0.0f;

	for (auto& voice : voices)
		voice.envelope.reset();
}

void Synth::render(float* output, int sample_count)
{
	const auto shape = EnvelopeShape::make(attack.value() / MILLISECONDS, decay.value() / MILLISECONDS, sustain.value() / PERCENT, release.value() / MILLISECONDS, sample_rate);

	for (auto& voice : voices)
		if (voice.envelope.is_active())
			render_voice(voice, output, sample_count, shape);
}

void Synth::render_voice(Voice& voice, float* output, int sample_count, const EnvelopeShape& shape) const
{
	const auto hertz = CONCERT_PITCH_HERTZ * std::exp2(((float) voice.pitch - CONCERT_PITCH + bend_semitones + voice.bend_semitones) / SEMITONES_PER_OCTAVE);
	const auto step = hertz / (float) sample_rate;
	const auto shape_of_wave = (Wave) juce::roundToInt(wave.value());

	for (int index = 0; index < sample_count; ++index) {
		output[index] += VOICE_LEVEL * voice.velocity * voice.envelope.next(shape) * wave_at(shape_of_wave, voice.phase, step);
		voice.phase += step;
		voice.phase -= std::floor(voice.phase);
	}
}

void Synth::apply_tone(float* output, int sample_count)
{
	cutoff_hertz.setTargetValue(cutoff.value());
	gain.setTargetValue(juce::Decibels::decibelsToGain(volume.value()));

	for (int index = 0; index < sample_count; ++index) {
		if (cutoff_hertz.isSmoothing()) {
			cutoff_hertz.getNextValue();
			update_filter();
		}

		output[index] = filter.process(output[index]) * gain.getNextValue();
	}
}

void Synth::update_filter()
{
	const auto highest = (float) sample_rate * HIGHEST_CUTOFF_SHARE;
	filter.set(SvfCoefficients::make(FilterShape::lowpass, sample_rate, std::min(cutoff_hertz.getCurrentValue(), highest), FILTER_Q));
}
