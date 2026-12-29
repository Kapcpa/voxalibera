#pragma once

#include "core/project/model.h"

struct ParameterAddress
{
	enum class Kind
	{
		volume,
		pan,
		send,
		effect,
	};

	Kind kind = Kind::volume;
	TrackId track;
	TrackId bus;
	PluginId plugin;
	juce::String parameter;

	static ParameterAddress volume_of(TrackId track) { return {Kind::volume, track, {}, {}, {}}; }
	static ParameterAddress pan_of(TrackId track) { return {Kind::pan, track, {}, {}, {}}; }
	static ParameterAddress send_of(TrackId track, TrackId bus) { return {Kind::send, track, bus, {}, {}}; }
	static ParameterAddress effect_of(PluginId plugin, const juce::String& parameter) { return {Kind::effect, {}, {}, plugin, parameter}; }

	bool operator==(const ParameterAddress&) const = default;
};

AutomationCurve automation_of(const Project& project, const ParameterAddress& address);
bool can_automate(const Project& project, const ParameterAddress& address);
void store_automation(Project& project, const ParameterAddress& address, const AutomationCurve& curve);
