#pragma once

#include "core/project/model.h"

struct AppContext;

juce::StringArray import_samples(AppContext& context, TrackId rack, const juce::StringArray& paths);
bool replace_sample(AppContext& context, TrackId sound, const juce::File& file);
