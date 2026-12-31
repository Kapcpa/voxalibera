#pragma once

#include <juce_core/juce_core.h>

struct _snd_seq;

juce::String full_midi_name(const juce::String& client, const juce::String& port);

class MidiPortNames
{
public:
	MidiPortNames();
	~MidiPortNames();

	juce::String name_of(const juce::String& identifier, const juce::String& port) const;

private:
	_snd_seq* sequencer = nullptr;

	JUCE_DECLARE_NON_COPYABLE(MidiPortNames)
};
