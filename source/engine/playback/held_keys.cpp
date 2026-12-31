#include "engine/playback/held_keys.h"

namespace
{
	constexpr size_t SHORTEST_MESSAGE = 2;
	constexpr size_t NOTE_MESSAGE = 3;
	constexpr int KIND_MASK = 0xf0;
	constexpr int CHANNEL_MASK = 0x0f;
	constexpr int NOTE_OFF = 0x80;
	constexpr int NOTE_ON = 0x90;
	constexpr int CONTROLLER = 0xb0;
	constexpr int SYSTEM = 0xf0;
	constexpr int SUSTAIN_PEDAL = 64;
	constexpr int ALL_SOUND_OFF = 120;
	constexpr int ALL_NOTES_OFF = 123;
	constexpr int BEND_CENTRE = 8192;
}

void HeldKeys::follow(std::span<const juce::uint8> message)
{
	if (message.size() < SHORTEST_MESSAGE)
		return;

	const auto kind = message[0] & KIND_MASK;
	const auto channel = (size_t) (message[0] & CHANNEL_MASK);

	if (kind < NOTE_OFF || kind == SYSTEM)
		return;

	if (kind == CONTROLLER && (message[1] == ALL_SOUND_OFF || message[1] == ALL_NOTES_OFF)) {
		forget_channel(channel);
		return;
	}

	used_channels.set(channel);

	if (message.size() == NOTE_MESSAGE && (kind == NOTE_ON || kind == NOTE_OFF))
		keys.set(channel * PITCHES + message[1] % PITCHES, kind == NOTE_ON && message[2] > 0);
}

void HeldKeys::release_into(juce::MidiBuffer& events, int sample)
{
	for (size_t channel = 0; channel < CHANNELS; ++channel) {
		if (!used_channels.test(channel))
			continue;

		const auto number = (int) channel + 1;

		for (size_t pitch = 0; pitch < PITCHES; ++pitch)
			if (keys.test(channel * PITCHES + pitch))
				events.addEvent(juce::MidiMessage::noteOff(number, (int) pitch), sample);

		events.addEvent(juce::MidiMessage::controllerEvent(number, SUSTAIN_PEDAL, 0), sample);
		events.addEvent(juce::MidiMessage::pitchWheel(number, BEND_CENTRE), sample);
		events.addEvent(juce::MidiMessage::allNotesOff(number), sample);
	}

	keys.reset();
	used_channels.reset();
}

void HeldKeys::forget_channel(size_t channel)
{
	for (size_t pitch = 0; pitch < PITCHES; ++pitch)
		keys.reset(channel * PITCHES + pitch);
}
