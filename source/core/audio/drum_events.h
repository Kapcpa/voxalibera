#pragma once

#include "core/project/model.h"
#include "engine/drum_voices.h"

#include <span>
#include <vector>

std::int64_t swung_position(std::int64_t position, float swing);
DrumEvent audition_of(const DrumSample& sample, double sample_rate, double file_rate);
std::vector<DrumEvent> drum_events(const Track& rack, std::span<const PatternClip> clips, const Track& sound, const Tempo& tempo, double sample_rate, double file_rate);
std::vector<DrumEvent> drum_events(const Track& rack, const Track& sound, const Tempo& tempo, double sample_rate, double file_rate);
