#include "core/automation_editor.h"

#include <algorithm>

AutomationEditor::AutomationEditor(Project& project, EditHistory& edits) : project(project), edits(edits)
{
}

size_t AutomationEditor::add_point(const ParameterAddress& address, AutomationPoint point, const juce::String& gesture)
{
	auto curve = automation_of(project, address);
	const auto place = std::ranges::upper_bound(curve.points, point.position, {}, &AutomationPoint::position);
	const auto index = (size_t) (place - curve.points.begin());
	curve.points.insert(place, point);
	edits.begin("Add Automation Point", gesture).set_automation(address, curve);
	return index;
}

void AutomationEditor::move_point(const ParameterAddress& address, size_t index, std::int64_t position, float value, const juce::String& gesture)
{
	auto curve = automation_of(project, address);
	auto& points = curve.points;

	if (index >= points.size())
		return;

	const auto earliest = index > 0 ? points[index - 1].position : 0;
	const auto latest = index + 1 < points.size() ? points[index + 1].position : std::max(position, earliest);
	points[index].position = std::clamp(position, earliest, latest);
	points[index].value = value;
	edits.begin("Move Automation Point", gesture).set_automation(address, curve);
}

void AutomationEditor::remove_point(const ParameterAddress& address, size_t index)
{
	auto curve = automation_of(project, address);

	if (index >= curve.points.size())
		return;

	curve.points.erase(curve.points.begin() + (std::ptrdiff_t) index);
	edits.begin("Delete Automation Point").set_automation(address, curve);
}

void AutomationEditor::set_bend(const ParameterAddress& address, size_t index, float bend, const juce::String& gesture)
{
	auto curve = automation_of(project, address);

	if (index >= curve.points.size())
		return;

	curve.points[index].bend = std::clamp(bend, -1.0f, 1.0f);
	edits.begin("Bend Automation", gesture).set_automation(address, curve);
}

void AutomationEditor::clear(const ParameterAddress& address)
{
	if (!automation_of(project, address).is_empty())
		edits.begin("Clear Automation").set_automation(address, {});
}

void AutomationEditor::show_lanes(Edit& edit, const Track& track)
{
	auto lanes = track.automation_lanes;

	for (const auto& address : automated_parameters(track))
		if (std::ranges::find(lanes, address) == lanes.end())
			lanes.push_back(address);

	if (std::ranges::none_of(lanes, [&](const auto& address) { return belongs_to(address, track); }))
		lanes.push_back(ParameterAddress::volume_of(track.id));

	const auto id = track.id;
	edit.set(id, &Track::automation_lanes, lanes);
	edit.set(id, &Track::shows_automation, true);
}

void AutomationEditor::toggle_lanes(const std::vector<TrackId>& tracks)
{
	std::vector<TrackId> targets;

	for (const auto id : tracks)
		if (project.index_of(id) != Project::NOT_FOUND)
			targets.push_back(id);

	if (targets.empty())
		return;

	const auto hide = !shown_automation(*project.find_track(targets.front())).empty();
	auto edit = edits.begin(hide ? "Hide Automation" : "Show Automation");

	for (const auto id : targets) {
		if (hide)
			edit.set(id, &Track::shows_automation, false);
		else
			show_lanes(edit, *project.find_track(id));
	}
}

void AutomationEditor::add_lane(TrackId id, const ParameterAddress& address)
{
	const auto* track = project.find_track(id);

	if (track == nullptr || std::ranges::find(track->automation_lanes, address) != track->automation_lanes.end())
		return;

	auto lanes = track->automation_lanes;
	lanes.push_back(address);
	edits.begin("Add Automation Lane").set(id, &Track::automation_lanes, lanes);
}

void AutomationEditor::change_lane(TrackId id, const ParameterAddress& from, const ParameterAddress& to)
{
	const auto* track = project.find_track(id);

	if (track == nullptr || from == to)
		return;

	auto lanes = track->automation_lanes;
	const auto changed = std::ranges::find(lanes, from);

	if (changed == lanes.end())
		return;

	if (const auto existing = std::ranges::find(lanes, to); existing != lanes.end())
		std::iter_swap(changed, existing);
	else
		*changed = to;

	edits.begin("Change Automation Lane").set(id, &Track::automation_lanes, lanes);
}

void AutomationEditor::hide_lane(TrackId id, const ParameterAddress& address)
{
	const auto* track = project.find_track(id);

	if (track == nullptr)
		return;

	auto lanes = track->automation_lanes;

	if (std::erase(lanes, address) == 0)
		return;

	auto edit = edits.begin("Hide Automation Lane");
	edit.set(id, &Track::automation_lanes, lanes);

	if (shown_automation(*track).empty())
		edit.set(id, &Track::shows_automation, false);
}
