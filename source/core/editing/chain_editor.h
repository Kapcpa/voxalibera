#pragma once

#include "core/project/edit_history.h"
#include "core/selection.h"

class ChainEditor
{
public:
	ChainEditor(Project& project, EditHistory& edits, Selection& selection);

	PluginId add(TrackId track, const Plugin& plugin);
	PluginId insert(TrackId track, const Plugin& plugin, size_t position);
	PluginId set_instrument(TrackId track, const Plugin& instrument);
	void remove(PluginId id);
	void move(PluginId id, TrackId target, size_t position);
	void toggle_bypass(PluginId id);

private:
	Project& project;
	EditHistory& edits;
	Selection& selection;
};
