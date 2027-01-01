#include "app/command_state.h"

#include "app/commands.h"

#include <algorithm>

namespace
{
	juce::String describe_deletion(const Selection& selection, const Project& project)
	{
		if (!selection.notes.empty())
			return selection.notes.size() == 1 ? "Delete Note" : "Delete Notes";

		if (!selection.steps.empty())
			return selection.steps.size() == 1 ? "Delete Step" : "Delete Steps";

		if (selection.plugin.is_valid())
			return "Delete Effect";

		if (!selection.clips.empty())
			return selection.clips.size() == 1 ? "Delete Clip" : "Delete Clips";

		if (!selection.tracks.empty() && project.find_rack_of(selection.tracks.front()) != nullptr)
			return selection.tracks.size() == 1 ? "Delete Sound" : "Delete Sounds";

		if (!selection.tracks.empty())
			return selection.tracks.size() == 1 ? "Delete Track" : "Delete Tracks";

		return "Delete";
	}
}

bool is_available(juce::CommandID id, const AppContext& context)
{
	switch (id) {
		case command::UNDO:
			return context.edits.can_undo();
		case command::REDO:
			return context.edits.can_redo();
		case command::NEW_PROJECT:
		case command::OPEN_PROJECT:
		case command::SAVE_PROJECT:
		case command::SAVE_PROJECT_AS:
		case command::CLEAN_UP_PROJECT:
		case command::TOGGLE_LOOP:
			return !context.recorder.is_recording();
		case command::EXPORT_MIX:
			return !context.recorder.is_recording() && project_end(context.project, context.engine.sample_rate.load()) > 0;
		case command::SPLIT:
			return !context.selection.clips.empty() && !context.recorder.is_recording();
		case command::DELETE_SELECTION:
			return !context.selection.tracks.empty() || !context.selection.clips.empty() || !context.selection.steps.empty() || !context.selection.notes.empty() || context.selection.plugin.is_valid();
		case command::MOVE_NOTES_UP:
		case command::MOVE_NOTES_DOWN:
		case command::MOVE_NOTES_OCTAVE_UP:
		case command::MOVE_NOTES_OCTAVE_DOWN:
		case command::TOGGLE_SLIDES:
		case command::MOVE_NOTES_LEFT:
		case command::MOVE_NOTES_RIGHT:
			return !context.selection.notes.empty();
		case command::TRACK_SETTINGS:
			return !context.selection.tracks.empty() && context.project.has_input(context.selection.tracks.front()) && !context.recorder.is_recording();
		case command::ARM_TRACKS:
			return std::ranges::any_of(context.selection.tracks, [&](TrackId track) { return context.project.has_input(track); });
		case command::GROUP_INTO_BUS:
			return std::ranges::any_of(context.selection.tracks, [&](TrackId track) { return context.project.find_rack_of(track) == nullptr; });
		case command::SEND_TO_NEW_BUS:
		case command::MUTE_TRACKS:
		case command::SOLO_TRACKS:
		case command::BYPASS_TRACK_PLUGINS:
			return !context.selection.tracks.empty();
		case command::EXPAND_TRACKS:
			return !context.selection.tracks.empty() || context.selection.master;
		case command::MOVE_TRACKS_UP:
		case command::MOVE_TRACKS_DOWN:
			return !context.selection.tracks.empty() && !context.recorder.is_recording();
		default:
			return true;
	}
}

void describe_state(juce::CommandID id, const AppContext& context, const MainView& view, juce::ApplicationCommandInfo& info)
{
	if (id == command::UNDO && context.edits.can_undo())
		info.shortName = "Undo " + context.edits.undo_name();

	if (id == command::REDO && context.edits.can_redo())
		info.shortName = "Redo " + context.edits.redo_name();

	if (id == command::DELETE_SELECTION)
		info.shortName = describe_deletion(context.selection, context.project);

	if (id == command::TOGGLE_MIXER)
		info.setTicked(view.is_mixer_visible());

	if (id == command::TOGGLE_PLUGIN_CHAIN)
		info.setTicked(view.is_plugin_chain_visible());

	if (id == command::TOGGLE_DRUM_RACK)
		info.setTicked(view.is_drum_rack_visible());

	if (id == command::QUANTIZE && !view.piano_roll.clip().is_valid())
		info.setActive(false);

	if (id == command::TOGGLE_PIANO_ROLL)
		info.setTicked(view.is_piano_roll_visible());

	if (id == command::TOGGLE_BUSES)
		info.setTicked(context.project.shows_buses);

	if (id == command::TOGGLE_LOOP)
		info.setTicked(context.project.loop.enabled);

	if (id == command::TOGGLE_METRONOME)
		info.setTicked(context.project.metronome);

	if (id == command::TOGGLE_COUNT_IN)
		info.setTicked(context.project.count_in);

	if (id == command::TOGGLE_SNAP)
		info.setTicked(context.project.grid.snap);

	if (id == command::ADAPTIVE_GRID)
		info.setTicked(context.project.grid.adaptive);

	if (id == command::TRIPLET_GRID)
		info.setTicked(context.project.grid.triplets);
}
