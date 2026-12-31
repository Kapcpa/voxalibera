#include "core/editing/chain_editor.h"

#include <algorithm>

ChainEditor::ChainEditor(Project& project, EditHistory& edits, Selection& selection) : project(project), edits(edits), selection(selection)
{
}

PluginId ChainEditor::add(TrackId id, const Plugin& plugin)
{
	const auto* track = project.find_track(id);
	return track == nullptr ? PluginId{} : insert(id, plugin, track->plugins.size());
}

PluginId ChainEditor::insert(TrackId id, const Plugin& plugin, size_t position)
{
	return edits.begin("Add " + plugin.name).add_plugin(id, plugin, position);
}

PluginId ChainEditor::set_instrument(TrackId id, const Plugin& instrument)
{
	return edits.begin("Add " + instrument.name).set_instrument(id, instrument);
}

void ChainEditor::remove(PluginId id)
{
	const auto* plugin = project.find_plugin(id);

	if (plugin == nullptr)
		return;

	edits.begin("Remove " + plugin->name).remove_plugin(id);

	if (selection.plugin == id)
		selection.clear_chain();
}

void ChainEditor::move(PluginId id, TrackId target, size_t position)
{
	const auto* plugin = project.find_plugin(id);
	const auto* source = project.find_track_of(id);

	if (plugin == nullptr || is_instrument(*source, id) || project.find_track(target) == nullptr)
		return;

	const auto current_position = (size_t) (plugin - source->plugins.data());
	const auto last_position = source->id == target ? source->plugins.size() - 1 : project.find_track(target)->plugins.size();
	position = std::min(position, last_position);

	if (source->id == target && position == current_position)
		return;

	edits.begin("Move " + plugin->name).move_plugin(id, target, position);
}

void ChainEditor::toggle_bypass(PluginId id)
{
	if (const auto* plugin = project.find_plugin(id))
		edits.begin("Bypass " + plugin->name).set(id, &Plugin::bypass, !plugin->bypass);
}
