#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

ClipId split_pattern_clip(Edit& edit, const Project& project, ClipId id, std::int64_t tick);

class PatternEditor
{
public:
	static constexpr std::int64_t MIN_CLIP_LENGTH = TICKS_PER_BEAT / 8;

	PatternEditor(Project& project, EditHistory& edits, Selection& selection);

	void add_clip(TrackId rack, std::int64_t tick);
	void add_clip(TrackId rack, PatternId pattern, std::int64_t tick);
	void add_clip_of_new_pattern(TrackId rack, std::int64_t tick);
	void use_pattern(ClipId clip, PatternId pattern);
	void use_new_pattern(ClipId clip);
	void use_copy_of_pattern(ClipId clip);
	void set_clip_start(ClipId clip, std::int64_t tick);
	void set_clip_end(ClipId clip, std::int64_t tick);

private:
	void place_clip(Edit& edit, const Track& rack, const Pattern& pattern, std::int64_t tick);
	void switch_to_added(const juce::String& action_name, ClipId clip, Pattern pattern);
	Pattern empty_pattern(const Track& rack) const;

	Project& project;
	EditHistory& edits;
	Selection& selection;
};
