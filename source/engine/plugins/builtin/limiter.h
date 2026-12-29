#pragma once

#include "engine/dsp/fractional_delay.h"
#include "engine/dsp/sliding_window.h"
#include "engine/plugins/builtin/builtin_processor.h"

#include <array>

class Limiter : public BuiltinProcessor
{
public:
	Limiter();

	void prepare(const PluginProcessContext& context) override;
	void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead) override;
	int latency_samples() const override { return lookahead; }
	int tail_samples() const override;
	ReductionMeter* reduction_meter() override { return &meter; }

private:
	static constexpr size_t CHANNELS = 2;

	void set_targets();
	float gain_for(float peak, float highest, float releasing);

	BuiltinParameter& input;
	BuiltinParameter& ceiling;
	BuiltinParameter& release;

	std::array<FractionalDelay, CHANNELS> delays;
	SlidingMinimum lowest_ahead;
	SlidingAverage smoothing;
	ReductionMeter meter;
	juce::SmoothedValue<float> input_gain;
	juce::SmoothedValue<float> ceiling_gain;
	float released_gain = 1.0f;
	int lookahead = 0;
	double sample_rate = 48000.0;
};
