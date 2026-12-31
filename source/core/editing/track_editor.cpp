#include "core/editing/track_editor.h"

#include "core/project/routing.h"

#include <algorithm>

namespace
{
	constexpr auto AUDIO_NAME = "Audio";
	constexpr auto INSTRUMENT_NAME = "Instrument";
}

TrackEditor::TrackEditor(Project& project, EditHistory& edits, Selection& selection) : project(project), edits(edits), selection(selection)
{
}

juce::String TrackEditor::next_default_name(TrackKind kind) const
{
	return juce::String(kind == TrackKind::instrument ? INSTRUMENT_NAME : AUDIO_NAME) + " " + juce::String(project.tracks.size() + 1);
}

size_t TrackEditor::insert_position() const
{
	int position = Project::NOT_FOUND;

	for (const auto id : selection.tracks)
		position = std::max(position, project.index_of(id));

	return position == Project::NOT_FOUND ? project.tracks.size() : (size_t) position + 1;
}

TrackId TrackEditor::add(const TrackSettings& settings)
{
	auto edit = edits.begin("Add Track");
	return add(edit, settings);
}

TrackId TrackEditor::add(Edit& edit, const TrackSettings& settings)
{
	const auto is_instrument = settings.kind == TrackKind::instrument;
	Track track;
	track.name = settings.name.isNotEmpty() ? settings.name : next_default_name(settings.kind);
	track.kind = settings.kind;
	track.channels = is_instrument ? TrackChannels::stereo : settings.channels;
	track.input = is_instrument ? TrackInput{TrackInput::NONE} : settings.input;
	track.midi_input = settings.midi_input;
	track.colour = TRACK_COLOURS[(size_t) project.next_id % TRACK_COLOURS.size()].argb;

	const auto id = edit.add_track(track, insert_position());
	selection.select_only(id);
	return id;
}

void TrackEditor::change_settings(TrackId id, const TrackSettings& settings)
{
	const auto* track = project.find_track(id);

	if (track == nullptr)
		return;

	const auto name = settings.name.trim().isNotEmpty() ? settings.name.trim() : track->name;

	const auto is_instrument = track->kind == TrackKind::instrument;
	const auto channels = is_instrument ? track->channels : settings.channels;
	const auto input = is_instrument ? track->input : settings.input;

	if (name == track->name && channels == track->channels && input == track->input && settings.midi_input == track->midi_input)
		return;

	auto edit = edits.begin("Track Settings");
	edit.set(id, &Track::name, name);
	edit.set(id, &Track::channels, channels);
	edit.set(id, &Track::input, input);
	edit.set(id, &Track::midi_input, settings.midi_input);
}

void TrackEditor::set_midi_input(TrackId id, const TrackMidiInput& input)
{
	const auto* track = project.find_track(id);

	if (track != nullptr && input != track->midi_input)
		edits.begin("MIDI Input").set(id, &Track::midi_input, input);
}

void TrackEditor::remove_selected()
{
	if (selection.tracks.empty())
		return;

	auto edit = edits.begin(selection.tracks.size() == 1 ? "Delete Track" : "Delete Tracks");

	for (const auto id : selection.tracks) {
		if (project.is_bus(id))
			detach_bus(project, edit, *project.find_track(id));

		edit.remove_track(id);
	}

	selection.clear();
}

void TrackEditor::rename(TrackId id, const juce::String& name)
{
	if (name.trim().isEmpty())
		return;

	edits.begin("Rename Track").set(id, &Track::name, name.trim());
}

void TrackEditor::move_selected(int direction)
{
	if (direction != 1 && direction != -1)
		return;

	auto sorted_tracks(selection.tracks);

	std::erase_if(sorted_tracks, [this](TrackId id) { return project.index_of(id) == Project::NOT_FOUND; });

	if (sorted_tracks.empty())
		return;

	std::sort(sorted_tracks.begin(), sorted_tracks.end(), [this](const TrackId& a, const TrackId& b) { return project.index_of(a) < project.index_of(b); });

	if (direction == 1)
		std::reverse(sorted_tracks.begin(), sorted_tracks.end());

	const auto leading = project.index_of(sorted_tracks.front());
	const auto edge = direction == 1 ? (int) project.tracks.size() - 1 : 0;

	if (leading == edge)
		return;

	auto edit = edits.begin(selection.tracks.size() == 1 ? "Move Track" : "Move Tracks", "move-tracks");

	for (auto id : sorted_tracks)
		edit.move_track(id, (size_t) (project.index_of(id) + direction));
}

void TrackEditor::move(TrackId id, size_t position)
{
	edits.begin("Move Track").move_track(id, position);
}

void TrackEditor::set_colour(TrackId id, std::uint32_t colour)
{
	edits.begin("Track Colour").set(id, &Track::colour, colour);
}

void TrackEditor::set_volume(TrackId id, float volume_db)
{
	edits.begin("Track Volume", "volume:" + juce::String(id.value)).set(id, &Track::volume_db, std::clamp(volume_db, Track::MIN_VOLUME_DB, Track::MAX_VOLUME_DB));
}

void TrackEditor::set_pan(TrackId id, float pan)
{
	edits.begin("Track Pan", "pan:" + juce::String(id.value)).set(id, &Track::pan, std::clamp(pan, -1.0f, 1.0f));
}

void TrackEditor::set_master_volume(float volume_db)
{
	edits.begin("Master Volume", "master-volume").set(&Project::master_volume_db, std::clamp(volume_db, Track::MIN_VOLUME_DB, Track::MAX_VOLUME_DB));
}

void TrackEditor::toggle(TrackId id, bool Track::* flag, const juce::String& action_name)
{
	if (const auto* track = project.find_track(id))
		edits.begin(action_name).set(id, flag, !(track->*flag));
}

void TrackEditor::toggle_selected(bool Track::* flag, const juce::String& action_name)
{
	auto targets = selection.tracks;

	if (selection.master && flag == &Track::expanded)
		targets = {MASTER_TRACK};

	if (flag == &Track::armed)
		std::erase_if(targets, [this](TrackId id) { return !project.has_input(id); });

	if (flag == &Track::expanded)
		std::erase_if(targets, [this](TrackId id) { return project.find_rack_of(id) != nullptr; });

	if (targets.empty())
		return;

	const auto* first = project.find_track(targets.front());
	const auto value = first != nullptr && !(first->*flag);
	auto edit = edits.begin(action_name);

	for (const auto id : targets)
		edit.set(id, flag, value);
}
