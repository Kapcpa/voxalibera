#pragma once

#include "engine/playback/held_keys.h"
#include "engine/plugins/plugin_processor.h"

#include <memory>
#include <vector>

class PluginChain
{
public:
	struct Slot
	{
		std::shared_ptr<PluginProcessor> processor;
		bool bypass = false;
		int plugin_id = 0;
		bool is_instrument = false;

		bool operator==(const Slot&) const = default;
	};

	explicit PluginChain(std::vector<Slot> slots);

	const std::vector<Slot>& slots() const { return chain; }
	int total_latency() const;
	int total_tail() const;
	void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead, const ChainAutomation& automation = {}, const juce::MidiBuffer* events = nullptr);

private:
	static void process_slot(const Slot& slot, juce::AudioBuffer<float>& buffer, int sample_count, PluginPlayhead playhead, std::span<const ParameterCurve> curves, const juce::MidiBuffer* events);
	void follow_keys(const juce::MidiBuffer& events);

	std::vector<Slot> chain;
	HeldKeys keys_down;
	int remaining_tail = 0;
	bool ringing = false;
};
