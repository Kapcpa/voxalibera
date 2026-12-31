#pragma once

#include "core/project/model.h"

#include <vector>

struct ClipNote
{
	std::int64_t start = 0;
	std::int64_t length = 0;
	int row = 0;
	float velocity = 1.0f;
};

struct ClipNotes
{
	std::vector<ClipNote> notes;
	int rows = 0;
};

ClipNotes clip_notes(const Track& rack, const PatternClip& clip);
ClipNotes clip_notes(const MidiClip& clip);
