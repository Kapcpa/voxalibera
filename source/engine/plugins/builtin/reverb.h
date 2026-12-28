#pragma once

#include "engine/dsp/filters.h"
#include "engine/dsp/fractional_delay.h"
#include "engine/plugins/builtin/builtin_processor.h"

#include <array>

class Reverb : public BuiltinProcessor
{
public:
	Reverb();

	void prepare(const PluginProcessContext& context) override;
	void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead) override;
	int tail_samples() const override;

private:
	static constexpr size_t CHANNELS = 2;
	static constexpr size_t DIFFUSERS = 4;
	static constexpr size_t LINES = 8;

	using Frame = std::array<float, CHANNELS>;

	struct Diffuser
	{
		FractionalDelay delay;
		size_t length = 1;
		float amount = 0.0f;

		float process(float input);
	};

	struct Input
	{
		FractionalDelay pre_delay;
		Svf low_cut;
		std::array<Diffuser, DIFFUSERS> diffusers;
	};

	struct Line
	{
		FractionalDelay delay;
		OnePole damping;
		float length = 0.0f;
		float feedback = 0.0f;
		float phase = 0.0f;
		float phase_step = 0.0f;

		float drift();
	};

	void set_targets();
	void update_room();
	void update_filters();
	Frame diffuse(const Frame& dry);
	Frame ring(const Frame& input);

	BuiltinParameter& size;
	BuiltinParameter& decay;
	BuiltinParameter& pre_delay;
	BuiltinParameter& damping;
	BuiltinParameter& low_cut;
	BuiltinParameter& mix;

	juce::SmoothedValue<float> size_scale;
	juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> decay_seconds;
	juce::SmoothedValue<float> pre_delay_samples;
	juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> damping_hertz;
	juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> low_cut_hertz;
	juce::SmoothedValue<float> dry_gain;
	juce::SmoothedValue<float> wet_gain;

	std::array<Input, CHANNELS> inputs;
	std::array<Line, LINES> lines;
	float drift_samples = 0.0f;
	float loudness = 1.0f;
	double sample_rate = 48000.0;
};
