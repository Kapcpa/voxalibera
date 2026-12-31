#include "core/automation/parameter_automation.h"

#include "engine/playback/levels.h"

#include <algorithm>

namespace
{
	auto find_track_curve(auto& project, const ParameterAddress& address) -> decltype(&project.find_track(address.track)->volume_automation)
	{
		auto* track = project.find_track(address.track);

		if (track == nullptr)
			return nullptr;

		if (address.kind == ParameterAddress::Kind::volume)
			return &track->volume_automation;

		if (address.kind == ParameterAddress::Kind::pan)
			return &track->pan_automation;

		const auto send = std::ranges::find(track->sends, address.bus, &Send::bus);
		return send == track->sends.end() ? nullptr : &send->automation;
	}
}

AutomationCurve automation_of(const Project& project, const ParameterAddress& address)
{
	if (address.kind == ParameterAddress::Kind::effect) {
		const auto* plugin = project.find_plugin(address.plugin);

		if (plugin == nullptr)
			return {};

		const auto found = plugin->automation.find(address.parameter);
		return found == plugin->automation.end() ? AutomationCurve{} : found->second;
	}

	const auto* curve = find_track_curve(project, address);
	return curve == nullptr ? AutomationCurve{} : *curve;
}

bool can_automate(const Project& project, const ParameterAddress& address)
{
	if (address.kind == ParameterAddress::Kind::effect)
		return address.parameter.isNotEmpty() && project.find_plugin(address.plugin) != nullptr;

	return find_track_curve(project, address) != nullptr;
}

void store_automation(Project& project, const ParameterAddress& address, const AutomationCurve& curve)
{
	if (address.kind != ParameterAddress::Kind::effect) {
		if (auto* existing = find_track_curve(project, address))
			*existing = curve;

		return;
	}

	auto* plugin = project.find_plugin(address.plugin);

	if (plugin == nullptr)
		return;

	if (curve.is_empty())
		plugin->automation.erase(address.parameter);
	else
		plugin->automation[address.parameter] = curve;
}

bool belongs_to(const ParameterAddress& address, const Track& track)
{
	if (address.kind == ParameterAddress::Kind::effect)
		return std::ranges::any_of(plugins_of(track), [&](const Plugin* plugin) { return plugin->id == address.plugin; });

	if (address.kind == ParameterAddress::Kind::send && std::ranges::find(track.sends, address.bus, &Send::bus) == track.sends.end())
		return false;

	return address.track == track.id;
}

std::vector<ParameterAddress> automated_parameters(const Track& track)
{
	std::vector<ParameterAddress> automated;

	if (!track.volume_automation.is_empty())
		automated.push_back(ParameterAddress::volume_of(track.id));

	if (!track.pan_automation.is_empty())
		automated.push_back(ParameterAddress::pan_of(track.id));

	for (const auto& send : track.sends)
		if (!send.automation.is_empty())
			automated.push_back(ParameterAddress::send_of(track.id, send.bus));

	for (const auto* plugin : plugins_of(track))
		for (const auto& [parameter, curve] : plugin->automation)
			automated.push_back(ParameterAddress::effect_of(plugin->id, parameter));

	return automated;
}

std::vector<ParameterAddress> all_automation_lanes(const Track& track)
{
	auto lanes = track.automation_lanes;

	for (const auto& address : automated_parameters(track))
		if (std::ranges::find(lanes, address) == lanes.end())
			lanes.push_back(address);

	return lanes;
}

std::vector<ParameterAddress> shown_automation(const Track& track)
{
	auto shown = track.expanded ? all_automation_lanes(track) : std::vector<ParameterAddress>{};
	std::erase_if(shown, [&](const ParameterAddress& address) { return !belongs_to(address, track); });
	return shown;
}

float position_of_value(ParameterAddress::Kind kind, float value)
{
	if (kind == ParameterAddress::Kind::effect)
		return std::clamp(value, 0.0f, 1.0f);

	return kind == ParameterAddress::Kind::pan ? (std::clamp(value, -1.0f, 1.0f) + 1.0f) / 2.0f : fader_position(value);
}

float value_at_position(ParameterAddress::Kind kind, float position)
{
	const auto inside = std::clamp(position, 0.0f, 1.0f);

	if (kind == ParameterAddress::Kind::effect)
		return inside;

	return kind == ParameterAddress::Kind::pan ? 2.0f * inside - 1.0f : fader_level(inside);
}

AutomationCurve curve_of_positions(ParameterAddress::Kind kind, AutomationCurve curve)
{
	for (auto& point : curve.points)
		point.value = position_of_value(kind, point.value);

	return curve;
}
