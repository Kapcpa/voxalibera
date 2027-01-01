#pragma once

#include "core/project/model.h"
#include "core/selection.h"

#include <vector>

struct CopiedClip
{
	TrackId track;
	Clip clip;
};

struct CopiedPatternClip
{
	TrackId rack;
	PatternClip clip;
};

struct CopiedMidiClip
{
	TrackId track;
	MidiClip clip;
};

struct CopiedClips
{
	bool is_empty() const { return count() == 0; }
	size_t count() const { return clips.size() + pattern_clips.size() + midi_clips.size(); }

	std::vector<CopiedClip> clips;
	std::vector<CopiedPatternClip> pattern_clips;
	std::vector<CopiedMidiClip> midi_clips;
};

std::vector<Note> selected_notes(const Selection& selection, const Project& project);
CopiedClips copies_of(const Selection& selection, const Project& project);

struct CopiedSpan
{
	std::int64_t start = 0;
	std::int64_t end = 0;
};

CopiedSpan span_of(const CopiedClips& copies, const Tempo& tempo, double rate);

struct Clipboard
{
	void copy(const Selection& selection, const Project& project, double device_rate);
	void copy_notes(const Selection& selection, const Project& project);
	void clear();

	CopiedClips copies;
	std::vector<Note> notes;
};
