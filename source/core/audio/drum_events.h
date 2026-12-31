#pragma once

#include "core/project/model.h"
#include "engine/playback/drum_voices.h"

#include <vector>

std::int64_t swung_position(std::int64_t position, float swing);
std::int64_t repeat_position(const Note& note, int repeat, float swing);
DrumEvent audition_of(const DrumSample& sample, double sample_rate, double file_rate);
std::vector<DrumEvent> drum_events(const Track& rack, const Track& sound, const Tempo& tempo, double sample_rate, double file_rate);
