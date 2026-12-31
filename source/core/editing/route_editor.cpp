#include "core/editing/route_editor.h"

#include "core/project/routing.h"

#include <algorithm>

namespace
{
	constexpr auto DEFAULT_BUS_NAME = "Bus";
}

RouteEditor::RouteEditor(Project& project, EditHistory& edits, Selection& selection) : project(project), edits(edits), selection(selection)
{
}

Track RouteEditor::new_bus() const
{
	Track bus;
	bus.name = juce::String(DEFAULT_BUS_NAME) + " " + juce::String(project.buses.size() + 1);
	bus.channels = TrackChannels::stereo;
	bus.input = {TrackInput::NONE};
	bus.colour = TRACK_COLOURS[(size_t) project.next_id % TRACK_COLOURS.size()].argb;
	return bus;
}

TrackId RouteEditor::add_bus()
{
	const auto id = edits.begin("Add Bus").add_bus(new_bus());
	selection.select_only(id);
	return id;
}

void RouteEditor::connect_outputs(Edit& edit, const std::vector<TrackId>& ids, TrackId target)
{
	for (const auto id : ids)
		if (const auto* track = project.find_track(id); track != nullptr && project.find_rack_of(id) == nullptr && track->output != target && can_route(project, id, target))
			edit.set(id, &Track::output, target);
}

void RouteEditor::set_output(const std::vector<TrackId>& ids, TrackId target)
{
	auto edit = edits.begin("Track Output");
	connect_outputs(edit, ids, target);
}

void RouteEditor::set_output_to_new_bus(std::vector<TrackId> ids)
{
	std::erase_if(ids, [this](TrackId id) { return project.find_rack_of(id) != nullptr; });

	if (ids.empty())
		return;

	const auto output_of = [&](TrackId id) { return project.find_track(id)->output; };
	const auto shared_output = output_of(ids.front());

	auto bus = new_bus();
	bus.output = std::ranges::all_of(ids, [&](TrackId id) { return output_of(id) == shared_output; }) ? shared_output : MASTER_TRACK;

	auto edit = edits.begin(ids.size() == 1 ? "Track Output" : "Group Tracks");
	const auto id = edit.add_bus(bus);
	connect_outputs(edit, ids, id);
	selection.select_only(id);
}

void RouteEditor::connect_sends(Edit& edit, const std::vector<TrackId>& ids, TrackId bus)
{
	for (const auto id : ids) {
		const auto* track = project.find_track(id);

		if (track == nullptr || !project.is_bus(bus) || !can_route(project, id, bus) || std::ranges::find(track->sends, bus, &Send::bus) != track->sends.end())
			continue;

		auto sends = track->sends;
		sends.push_back({bus});
		edit.set(id, &Track::sends, sends);
	}
}

void RouteEditor::add_send(const std::vector<TrackId>& ids, TrackId bus)
{
	auto edit = edits.begin("Add Send");
	connect_sends(edit, ids, bus);
}

void RouteEditor::add_send_to_new_bus(std::vector<TrackId> ids)
{
	if (ids.empty())
		return;

	auto edit = edits.begin("Add Send");
	const auto id = edit.add_bus(new_bus());
	connect_sends(edit, ids, id);
	selection.select_only(id);
}

void RouteEditor::remove_send(TrackId id, TrackId bus)
{
	const auto* track = project.find_track(id);

	if (track == nullptr)
		return;

	auto sends = track->sends;

	if (std::erase_if(sends, [bus](const Send& send) { return send.bus == bus; }) > 0)
		edits.begin("Remove Send").set(id, &Track::sends, sends);
}

void RouteEditor::change_send(TrackId id, TrackId bus, const juce::String& action_name, const juce::String& merge_key, const std::function<void(Send&)>& change)
{
	const auto* track = project.find_track(id);

	if (track == nullptr)
		return;

	auto sends = track->sends;
	const auto send = std::ranges::find(sends, bus, &Send::bus);

	if (send == sends.end())
		return;

	change(*send);
	edits.begin(action_name, merge_key).set(id, &Track::sends, sends);
}

void RouteEditor::set_send_level(TrackId id, TrackId bus, float level_db)
{
	change_send(id, bus, "Send Level", "send:" + juce::String(id.value) + ":" + juce::String(bus.value), [level_db](Send& send) { send.level_db = std::clamp(level_db, Track::MIN_VOLUME_DB, Track::MAX_VOLUME_DB); });
}

void RouteEditor::toggle_send_pre_fader(TrackId id, TrackId bus)
{
	change_send(id, bus, "Send Pre-fader", {}, [](Send& send) { send.pre_fader = !send.pre_fader; });
}
