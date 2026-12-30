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

std::vector<CopiedClip> copies_of(const Selection& selection, const Project& project);
std::vector<CopiedPatternClip> pattern_copies_of(const Selection& selection, const Project& project);

struct CopiedSpan
{
	std::int64_t start = 0;
	std::int64_t end = 0;
};

CopiedSpan span_of(const std::vector<CopiedClip>& clips, const std::vector<CopiedPatternClip>& pattern_clips, const Tempo& tempo, double rate);

struct Clipboard
{
	void copy(const Selection& selection, const Project& project, double device_rate);
	bool is_empty() const { return clips.empty() && pattern_clips.empty(); }
	void clear();

	std::vector<CopiedClip> clips;
	std::vector<CopiedPatternClip> pattern_clips;
};
