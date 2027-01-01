#pragma once

#include "core/project/model.h"

#include <optional>
#include <vector>

struct Selection
{
	bool contains(TrackId id) const;
	bool contains(ClipId id) const;
	bool contains(const Step& step) const;
	bool contains(const ClipNoteId& note) const;
	void select_only(TrackId id);
	void select_master();
	void select_only(ClipId id);
	void toggle(TrackId id);
	void toggle(ClipId id);
	void toggle(const Step& step);
	void clear_steps();
	void toggle(const ClipNoteId& note);
	void select_notes(std::vector<ClipNoteId> selected);
	void clear_notes();
	void select_only(PluginId id);
	void select_gap(size_t position);
	void clear_chain();
	void deselect_clips();
	void clear();
	void forget_missing(const Project& project);

	std::vector<TrackId> tracks;
	bool master = false;
	std::vector<ClipId> clips;
	std::vector<Step> steps;
	std::vector<ClipNoteId> notes;
	PluginId plugin;
	std::optional<size_t> gap;
	int revision = 0;
};
