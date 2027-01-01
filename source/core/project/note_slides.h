#pragma once

#include "core/project/model.h"

#include <vector>

struct NoteSlide
{
	NoteId note;
	NoteId slide;
	int note_pitch = 0;
	std::int64_t start = 0;
	std::int64_t end = 0;
	float from = 0.0f;
	float to = 0.0f;

	float at(std::int64_t position) const;
};

std::vector<NoteSlide> note_slides(const MidiClip& clip);
