#pragma once

#include "engine/playback/drum_voices.h"

#include <juce_core/juce_core.h>

#include <vector>

enum class KitPiece
{
	unknown,
	middle,
	hat,
	tom,
	crash,
	ride,
};

struct SoundCharacter
{
	double brightness = 0.0;
	double pitch = 0.0;
};

struct KitSound
{
	KitPiece piece = KitPiece::unknown;
	SoundCharacter character;
	int named_height = 0;
};

KitPiece kit_piece_of(const juce::String& name);
int named_height_of(const juce::String& name);
SoundCharacter character_of(const SampleData& sample);
std::vector<float> kit_pans(const std::vector<KitSound>& sounds);
