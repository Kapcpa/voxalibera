#include "core/automation/automation_editor.h"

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

void AutomationEditor::add_lane(TrackId id, const ParameterAddress& address)
{
	const auto* track = project.find_track(id);

	if (track == nullptr)
		return;

	auto lanes = all_automation_lanes(*track);

	if (std::ranges::find(lanes, address) != lanes.end())
		return;

	lanes.push_back(address);
	edits.begin("Add Automation").set(id, &Track::automation_lanes, lanes);
}

void AutomationEditor::change_lane(TrackId id, const ParameterAddress& from, const ParameterAddress& to)
{
	const auto* track = project.find_track(id);

	if (track == nullptr)
		return;

	auto lanes = all_automation_lanes(*track);
	const auto changed = std::ranges::find(lanes, from);

	if (changed == lanes.end() || std::ranges::find(lanes, to) != lanes.end())
		return;

	if (automation_of(project, from).is_empty())
		*changed = to;
	else
		lanes.insert(changed + 1, to);

	edits.begin("Change Automation").set(id, &Track::automation_lanes, lanes);
}

void AutomationEditor::remove_lane(TrackId id, const ParameterAddress& address)
{
	const auto* track = project.find_track(id);

	if (track == nullptr)
		return;

	auto lanes = all_automation_lanes(*track);

	if (std::erase(lanes, address) == 0)
		return;

	auto edit = edits.begin("Delete Automation");
	edit.set_automation(address, {});
	edit.set(id, &Track::automation_lanes, lanes);
}
