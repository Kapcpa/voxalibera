#pragma once

#include "core/project/model.h"
#include "engine/playback/played_notes.h"

#include <vector>

std::vector<NoteEvent> note_events(const std::vector<MidiClip>& clips, const Tempo& tempo, double sample_rate);
