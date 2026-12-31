#include "engine/plugins/plugin_chain.h"

namespace
{
	constexpr float SILENCE = 1.0e-5f;
	constexpr int AUTOMATION_SAMPLES = 256;
	constexpr int PITCHES = 128;
	constexpr int LONGEST_MESSAGE = 3;
}

PluginChain::PluginChain(std::vector<Slot> slots) : chain(std::move(slots)), remaining_tail(total_tail())
{
}

int PluginChain::total_latency() const
{
	int total = 0;

	for (const auto& slot : chain)
		if (!slot.bypass)
			total += slot.processor->latency_samples();

	return total;
}

int PluginChain::total_tail() const
{
	int total = 0;

	for (const auto& slot : chain)
		if (!slot.bypass)
			total += slot.processor->tail_samples() + slot.processor->latency_samples();

	return total;
}

void PluginChain::process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead& playhead, const ChainAutomation& automation, const juce::MidiBuffer* events)
{
	const juce::ScopedNoDenormals no_denormals;
	const auto has_events = events != nullptr && !events->isEmpty();

	if (has_events)
		follow_keys(*events);

	const auto input_silent = !has_events && keys_down.none() && buffer.getMagnitude(0, sample_count) < SILENCE;

	if (input_silent && !ringing && remaining_tail <= 0)
		return;

	auto slot_playhead = playhead;

	for (size_t index = 0; index < chain.size(); ++index) {
		const auto& slot = chain[index];

		if (slot.bypass)
			continue;

		process_slot(slot, buffer, sample_count, slot_playhead, index < automation.size() ? automation[index] : std::span<const ParameterCurve>{}, slot.is_instrument ? events : nullptr);

		if (playhead.playing)
			slot_playhead.sample -= slot.processor->latency_samples();
	}

	ringing = buffer.getMagnitude(0, sample_count) >= SILENCE;
	remaining_tail = input_silent && !ringing ? remaining_tail - sample_count : total_tail();
}

void PluginChain::process_slot(const Slot& slot, juce::AudioBuffer<float>& buffer, int sample_count, PluginPlayhead playhead, std::span<const ParameterCurve> curves, const juce::MidiBuffer* events)
{
	const auto longest_part = curves.empty() ? sample_count : AUTOMATION_SAMPLES;
	const auto first_sample = playhead.sample;

	for (int offset = 0; offset < sample_count; offset += longest_part) {
		const auto count = std::min(longest_part, sample_count - offset);
		juce::AudioBuffer<float> part(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), offset, count);
		playhead.sample = playhead.playing ? playhead.loop.wrap(first_sample + offset) : first_sample;
		slot.processor->follow_automation(curves, playhead.sample);

		if (events != nullptr)
			slot.processor->receive(*events, offset, count);

		slot.processor->process(part, count, playhead);
	}
}

void PluginChain::follow_keys(const juce::MidiBuffer& events)
{
	for (const auto& event : events) {
		if (event.numBytes > LONGEST_MESSAGE)
			continue;

		const auto message = event.getMessage();

		if (message.isNoteOnOrOff())
			keys_down.set((size_t) ((message.getChannel() - 1) * PITCHES + message.getNoteNumber()), message.isNoteOn());
		else if (message.isAllNotesOff() || message.isAllSoundOff())
			keys_down.reset();
	}
}
