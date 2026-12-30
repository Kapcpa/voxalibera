#pragma once

#include "engine/drum_voices.h"

#include <juce_core/juce_core.h>

#include <map>
#include <memory>

class SamplePool
{
public:
	std::shared_ptr<const SampleData> get(const juce::File& file);
	void forget_unused();

private:
	std::map<juce::String, std::shared_ptr<const SampleData>> samples;
};
