#include "platform/alsa_midi.h"

#include <alsa/asoundlib.h>

juce::String full_midi_name(const juce::String& client, const juce::String& port)
{
	return client.isEmpty() || port.startsWithIgnoreCase(client) ? port : client + ": " + port;
}

MidiPortNames::MidiPortNames()
{
	if (snd_seq_open(&sequencer, "default", SND_SEQ_OPEN_OUTPUT, SND_SEQ_NONBLOCK) != 0)
		sequencer = nullptr;
}

MidiPortNames::~MidiPortNames()
{
	if (sequencer != nullptr)
		snd_seq_close(sequencer);
}

juce::String MidiPortNames::name_of(const juce::String& identifier, const juce::String& port) const
{
	if (sequencer == nullptr)
		return port;

	snd_seq_client_info_t* client = nullptr;
	snd_seq_client_info_alloca(&client);

	if (snd_seq_get_any_client_info(sequencer, identifier.upToFirstOccurrenceOf("-", false, false).getIntValue(), client) != 0)
		return port;

	return full_midi_name(juce::String::fromUTF8(snd_seq_client_info_get_name(client)), port);
}
