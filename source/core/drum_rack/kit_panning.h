#pragma once

#include "engine/drum_voices.h"

#include <juce_core/juce_core.h>

#include <vector>

enum class KitView
{
	drummer,
	audience,
	center,
};

enum class KitPiece
{
	unknown,
	middle,
	hat,
	tom,
	crash,
	ride,
};

struct KitSound
{
	KitPiece piece = KitPiece::unknown;
	double brightness = 0.0;
};

KitPiece kit_piece_of(const juce::String& name);
double brightness_of(const SampleData& sample);
std::vector<float> kit_pans(const std::vector<KitSound>& sounds, KitView view);
