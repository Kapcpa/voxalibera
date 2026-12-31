#include "core/automation/automatable_parameters.h"

#include "engine/playback/levels.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float PERCENT = 100.0f;

	juce::String describe_level(float level_db)
	{
		return level_db <= SILENT_DB ? juce::String("-inf dB") : juce::String(level_db, 1) + " dB";
	}

	const Send* find_send(const Project& project, const ParameterAddress& address)
	{
		const auto* track = project.find_track(address.track);

		if (track == nullptr)
			return nullptr;

		const auto found = std::ranges::find(track->sends, address.bus, &Send::bus);
		return found == track->sends.end() ? nullptr : &*found;
	}
}

juce::String describe_pan(float pan)
{
	const auto percent = juce::roundToInt(pan * PERCENT);
	return percent == 0 ? juce::String("C") : (percent < 0 ? "L" : "R") + juce::String(std::abs(percent));
}

std::vector<AutomatableParameter> track_parameters(const Project& project, const Track& track)
{
	std::vector<AutomatableParameter> parameters{{ParameterAddress::volume_of(track.id), "Volume"}};

	if (track.id != MASTER_TRACK)
		parameters.push_back({ParameterAddress::pan_of(track.id), "Pan"});

	for (const auto& send : track.sends)
		if (const auto* bus = project.find_track(send.bus))
			parameters.push_back({ParameterAddress::send_of(track.id, send.bus), "Send to " + bus->name});

	return parameters;
}

std::vector<ParameterGroup> effect_parameters(const PluginPool& plugins, const Track& track)
{
	std::vector<ParameterGroup> groups;

	for (const auto* plugin : plugins_of(track)) {
		const auto processor = plugins.find_instance(plugin->id);

		if (processor == nullptr)
			continue;

		ParameterGroup group{plugin->name, {}};

		for (const auto& parameter : processor->describe_parameters())
			group.parameters.push_back({ParameterAddress::effect_of(plugin->id, parameter.key), parameter.name});

		if (!group.parameters.empty())
			groups.push_back(std::move(group));
	}

	return groups;
}

juce::String parameter_name(const Project& project, const PluginPool& plugins, const ParameterAddress& address)
{
	switch (address.kind) {
		case ParameterAddress::Kind::volume:
			return "Volume";
		case ParameterAddress::Kind::pan:
			return "Pan";
		case ParameterAddress::Kind::send: {
			const auto* bus = project.find_track(address.bus);
			return bus != nullptr ? "Send to " + bus->name : juce::String("Send");
		}
		case ParameterAddress::Kind::effect:
			break;
	}

	const auto* plugin = project.find_plugin(address.plugin);
	const auto processor = plugins.find_instance(address.plugin);
	auto name = address.parameter;

	if (processor != nullptr)
		for (const auto& parameter : processor->describe_parameters())
			if (parameter.key == address.parameter)
				name = parameter.name;

	return plugin != nullptr ? plugin->name + ": " + name : name;
}

juce::String describe_position(const PluginPool& plugins, const ParameterAddress& address, float position)
{
	if (address.kind == ParameterAddress::Kind::pan)
		return describe_pan(value_at_position(address.kind, position));

	if (address.kind != ParameterAddress::Kind::effect)
		return describe_level(value_at_position(address.kind, position));

	if (const auto processor = plugins.find_instance(address.plugin))
		if (const auto index = processor->parameter_index(address.parameter); index != PluginProcessor::NO_PARAMETER)
			return processor->describe_value(index, position);

	return juce::String(juce::roundToInt(position * PERCENT)) + " %";
}

float chosen_position(const Project& project, const PluginPool& plugins, const ParameterAddress& address)
{
	if (address.kind == ParameterAddress::Kind::effect) {
		const auto processor = plugins.find_instance(address.plugin);
		const auto index = processor != nullptr ? processor->parameter_index(address.parameter) : PluginProcessor::NO_PARAMETER;
		return index != PluginProcessor::NO_PARAMETER ? processor->chosen_position(index) : 0.0f;
	}

	if (address.track == MASTER_TRACK)
		return position_of_value(address.kind, project.master_volume_db);

	if (address.kind == ParameterAddress::Kind::send) {
		const auto* send = find_send(project, address);
		return send != nullptr ? position_of_value(address.kind, send->level_db) : 0.0f;
	}

	const auto* track = project.find_track(address.track);

	if (track == nullptr)
		return 0.0f;

	return position_of_value(address.kind, address.kind == ParameterAddress::Kind::pan ? track->pan : track->volume_db);
}
