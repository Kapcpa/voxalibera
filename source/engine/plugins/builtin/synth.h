#pragma once

#include "engine/dsp/envelope.h"
#include "engine/dsp/filters.h"
#include "engine/playback/note_bends.h"
#include "engine/plugins/builtin/builtin_processor.h"

#include <array>

class Synth : public BuiltinProcessor
{
public:
	static constexpr size_t VOICES = 16;

	Synth();

	void prepare(const PluginProcessContext& context) override;
	void receive(const juce::MidiBuffer& events, int first_sample, int sample_count) override;
	void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead) override;
	int tail_samples() const override;

private:
	struct Voice
	{
		Envelope envelope;
		int pitch = 0;
		bool key_down = false;
		float velocity = 0.0f;
		float phase = 0.0f;
		float bend_semitones = 0.0f;
		std::int64_t started = 0;
	};

	void handle(const juce::MidiMessage& message);
	void start_note(int pitch, float velocity);
	void bend_voice(const VoiceBend& bend);
	void end_note(int pitch);
	void release_pedal();
	void end_all();
	void silence();
	Voice& voice_for(int pitch);
	void render(float* output, int sample_count);
	void render_voice(Voice& voice, float* output, int sample_count, const EnvelopeShape& shape) const;
	void apply_tone(float* output, int sample_count);
	void update_filter();

	BuiltinParameter& wave;
	BuiltinParameter& attack;
	BuiltinParameter& decay;
	BuiltinParameter& sustain;
	BuiltinParameter& release;
	BuiltinParameter& cutoff;
	BuiltinParameter& volume;

	std::array<Voice, VOICES> voices;
	Svf filter;
	juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoff_hertz;
	juce::SmoothedValue<float> gain;
	juce::MidiBuffer pending;
	std::int64_t notes_started = 0;
	float bend_semitones = 0.0f;
	bool pedal_down = false;
	double sample_rate = 48000.0;
};
