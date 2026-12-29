#pragma once

#include "engine/dsp/envelope_follower.h"
#include "engine/plugins/builtin/builtin_processor.h"

class Compressor : public BuiltinProcessor
{
public:
	Compressor();

	void prepare(const PluginProcessContext& context) override;
	void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead) override;
	int tail_samples() const override;
	ReductionMeter* reduction_meter() override { return &meter; }

private:
	void set_targets();

	BuiltinParameter& threshold;
	BuiltinParameter& ratio;
	BuiltinParameter& attack;
	BuiltinParameter& release;
	BuiltinParameter& knee;
	BuiltinParameter& makeup;
	BuiltinParameter& mix;

	EnvelopeFollower detector;
	EnvelopeFollower reduction;
	ReductionMeter meter;
	juce::SmoothedValue<float> makeup_gain;
	juce::SmoothedValue<float> wet_amount;
	double sample_rate = 48000.0;
};
