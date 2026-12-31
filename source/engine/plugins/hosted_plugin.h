#pragma once

#include "engine/plugins/plugin_processor.h"

#include <juce_audio_processors/juce_audio_processors.h>

class HostedPlugin : public PluginProcessor, private juce::AudioProcessorListener, private juce::AudioPlayHead
{
public:
	explicit HostedPlugin(std::unique_ptr<juce::AudioPluginInstance> loaded);
	~HostedPlugin() override;

	bool has_usable_layout() const { return std::max(input_channels, output_channels) <= MAX_CHANNELS && output_channels > 0; }

	void prepare(const PluginProcessContext& context) override;
	std::vector<PluginParameter> describe_parameters() const override;
	juce::String describe_value(int parameter, float position) const override;
	float chosen_position(int parameter) const override;
	int parameter_index(const juce::String& key) const override;
	void follow_automation(std::span<const ParameterCurve> curves, std::int64_t position) override;
	void receive(const juce::MidiBuffer& events, int first_sample, int sample_count) override;
	void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead) override;
	juce::MemoryBlock get_state() const override;
	void set_state(const juce::MemoryBlock& state) override;
	void set_non_realtime(bool non_realtime) override;
	int latency_samples() const override;
	int tail_samples() const override { return tail; }
	std::unique_ptr<juce::Component> create_editor() override;

private:
	static constexpr int MAX_CHANNELS = 2;

	void choose_layout();
	juce::Optional<PositionInfo> getPosition() const override;
	void audioProcessorParameterChanged(juce::AudioProcessor* processor, int parameter_index, float value) override;
	void audioProcessorChanged(juce::AudioProcessor* processor, const ChangeDetails& details) override;

	std::unique_ptr<juce::AudioPluginInstance> instance;
	juce::MidiBuffer midi;
	PluginPlayhead playhead_now;
	double sample_rate = 0.0;
	int input_channels = 0;
	int output_channels = 0;
	int tail = 0;
};
