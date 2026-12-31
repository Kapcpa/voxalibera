#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

struct Clipboard;
struct CopiedClips;
struct CopiedClip;

struct ClipMove
{
	std::int64_t delta = 0;
	int track_offset = 0;

	bool is_empty() const { return delta == 0 && track_offset == 0; }
};

class ClipEditor
{
public:
	ClipEditor(Project& project, EditHistory& edits, Selection& selection);

	ClipMove limit_move(ClipMove move, double device_rate) const;
	void move_selected(ClipMove move, double device_rate);
	void remove_selected();
	void split_selected(std::int64_t position, double device_rate);
	void comp(TrackId track, int lane, std::int64_t start, std::int64_t end);
	void choose_take(ClipId id);
	void keep_comp(TrackId track);
	void set_gain(ClipId id, float gain_db);
	void set_fade_in(ClipId id, std::int64_t fade_in);
	void set_fade_out(ClipId id, std::int64_t fade_out);
	void set_trim_left(ClipId id, std::int64_t trim_left);
	void set_trim_right(ClipId id, std::int64_t trim_right);
	void set_velocity_offset(ClipId id, int offset);
	void set_midi_start(ClipId id, std::int64_t tick);
	void set_midi_end(ClipId id, std::int64_t tick);
	void paste_clips(const Clipboard& clipboard, std::int64_t position, double device_rate);
	void duplicate_selected(double device_rate);

private:
	bool can_land(int track_offset) const;
	std::vector<ClipId> add_copies(Edit& edit, const CopiedClips& copies, std::int64_t offset, std::int64_t tick_offset);
	std::vector<ClipId> add_audio_copies(Edit& edit, const std::vector<CopiedClip>& copies, std::int64_t offset);
	void select_only(std::vector<ClipId> ids);
	void forget_inactive();

	Project& project;
	EditHistory& edits;
	Selection& selection;
};
