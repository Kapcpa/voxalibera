#include "core/selection.h"

#include <algorithm>

bool Selection::contains(TrackId id) const
{
	return id == MASTER_TRACK ? master : std::find(tracks.begin(), tracks.end(), id) != tracks.end();
}

bool Selection::contains(ClipId id) const
{
	return std::find(clips.begin(), clips.end(), id) != clips.end();
}

bool Selection::contains(const Step& step) const
{
	return std::ranges::find(steps, step) != steps.end();
}

bool Selection::contains(const ClipNoteId& note) const
{
	return std::ranges::find(notes, note) != notes.end();
}

void Selection::select_only(TrackId id)
{
	if (id == MASTER_TRACK) {
		select_master();
		return;
	}

	tracks = {id};
	master = false;
	clips.clear();
	clear_chain();
}

void Selection::select_master()
{
	tracks.clear();
	clips.clear();
	master = true;
	clear_chain();
}

void Selection::select_only(ClipId id)
{
	clips = {id};
	clear_chain();
}

void Selection::select_only(PluginId id)
{
	clips.clear();
	steps.clear();
	notes.clear();
	gap.reset();
	plugin = id;
	++revision;
}

void Selection::select_gap(size_t position)
{
	clips.clear();
	steps.clear();
	notes.clear();
	plugin = {};
	gap = position;
	++revision;
}

void Selection::clear_chain()
{
	steps.clear();
	notes.clear();
	plugin = {};
	gap.reset();
	++revision;
}

void Selection::deselect_clips()
{
	clips.clear();
	clear_chain();
}

void Selection::toggle(TrackId id)
{
	if (id == MASTER_TRACK) {
		select_master();
		return;
	}

	if (contains(id))
		std::erase(tracks, id);
	else
		tracks.push_back(id);

	master = false;
	clear_chain();
}

void Selection::toggle(ClipId id)
{
	if (contains(id))
		std::erase(clips, id);
	else
		clips.push_back(id);

	clear_chain();
}

void Selection::toggle(const Step& step)
{
	auto toggled = steps;

	if (contains(step))
		std::erase(toggled, step);
	else
		toggled.push_back(step);

	clear_chain();
	steps = std::move(toggled);
}

void Selection::clear_steps()
{
	if (steps.empty())
		return;

	steps.clear();
	++revision;
}

void Selection::toggle(const ClipNoteId& note)
{
	auto toggled = notes;

	if (contains(note))
		std::erase(toggled, note);
	else
		toggled.push_back(note);

	select_notes(std::move(toggled));
}

void Selection::select_notes(std::vector<ClipNoteId> selected)
{
	clear_chain();
	notes = std::move(selected);
}

void Selection::clear_notes()
{
	if (notes.empty())
		return;

	notes.clear();
	++revision;
}

void Selection::clear()
{
	tracks.clear();
	master = false;
	clips.clear();
	clear_chain();
}

void Selection::forget_missing(const Project& project)
{
	const auto removed_tracks = std::erase_if(tracks, [&](TrackId id) { return project.find_track(id) == nullptr; });
	const auto removed_clips = std::erase_if(clips, [&](ClipId id) { return !project.has_clip(id); });

	if (removed_tracks + removed_clips > 0)
		clear_chain();

	if (std::erase_if(steps, [&](const Step& step) { return find_note(project, step) == nullptr; }) > 0)
		++revision;

	const auto is_missing = [&](const ClipNoteId& note) {
		const auto* clip = project.find_midi_clip(note.clip);
		return clip == nullptr || clip->find_note(note.note) == nullptr;
	};

	if (std::erase_if(notes, is_missing) > 0)
		++revision;

	if (plugin.is_valid() && project.find_plugin(plugin) == nullptr)
		clear_chain();
}
