#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

#include <optional>

ClipId split_pattern_clip(Edit& edit, const Project& project, ClipId id, std::int64_t tick);

class PatternEditor
{
public:
	static constexpr std::int64_t MIN_CLIP_LENGTH = TICKS_PER_BEAT / 8;

	PatternEditor(Project& project, EditHistory& edits, Selection& selection);

	void add_to_track(PatternId pattern, std::int64_t tick);
	PatternId add_pattern(TrackId rack, PatternId copied);
	void use_pattern(PatternId pattern);
	void remove_pattern(PatternId pattern);
	std::optional<LoopRange> loop_range(PatternId pattern, std::int64_t tick) const;
	void set_clip_start(ClipId clip, std::int64_t tick);
	void set_clip_end(ClipId clip, std::int64_t tick);

private:
	std::vector<ClipId> selected_clips(TrackId rack) const;
	void put_in_selected_clips(Edit& edit, PatternId pattern);

	Project& project;
	EditHistory& edits;
	Selection& selection;
};
