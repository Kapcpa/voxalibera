#pragma once

#include "core/media/peaks.h"
#include "core/project/model.h"

Peaks pattern_peaks(const Track& rack, PatternClip clip, const Tempo& tempo, double rate, const PeakStore& samples);
