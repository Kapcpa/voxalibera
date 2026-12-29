#include "core/project/automation.h"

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
