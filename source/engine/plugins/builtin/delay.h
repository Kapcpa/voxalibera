#pragma once

#include "engine/dsp/filters.h"
#include "engine/dsp/fractional_delay.h"
#include "engine/plugins/builtin/builtin_processor.h"

#include <array>

class Delay : public BuiltinProcessor
{
public:
	Delay();

	void prepare(const PluginProcessContext& context) override;
	void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead) override;
	int tail_samples() const override;

private:
	static constexpr size_t CHANNELS = 2;

	struct Echo
	{
		FractionalDelay line;
		OnePole low_cut;
		OnePole high_cut;
	};

	void set_targets();
	void update_filters();
	float wanted_seconds(const Tempo& tempo) const;

	BuiltinParameter& note;
	BuiltinParameter& time;
	BuiltinParameter& feedback;
	BuiltinParameter& ping_pong;
	BuiltinParameter& low_cut;
	BuiltinParameter& high_cut;
	BuiltinParameter& mix;

	juce::SmoothedValue<float> delay_samples;
	juce::SmoothedValue<float> feedback_gain;
	juce::SmoothedValue<float> crossing;
	juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> low_cut_hertz;
	juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> high_cut_hertz;
	juce::SmoothedValue<float> dry_gain;
	juce::SmoothedValue<float> wet_gain;

	std::array<Echo, CHANNELS> echoes;
	std::atomic<float> current_seconds;
	bool started = false;
	double sample_rate = 48000.0;
};
