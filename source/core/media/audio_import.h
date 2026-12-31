#pragma once

#include "core/project/model.h"

#include <juce_audio_formats/juce_audio_formats.h>

class AppContext;

struct ImportPlace
{
	std::optional<TrackId> track;
	std::int64_t start = 0;
};

juce::String importable_audio_wildcard();
bool is_importable_audio(const juce::File& file);
std::unique_ptr<juce::AudioFormatReader> open_audio(const juce::File& file);
juce::String copy_audio_into_project(Project& project, const juce::File& file, juce::AudioFormatReader& reader);
bool import_audio_file(AppContext& context, const juce::File& file, ImportPlace import_place = {});
