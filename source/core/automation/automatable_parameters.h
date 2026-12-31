#pragma once

#include "core/automation/parameter_automation.h"
#include "core/plugins/plugin_pool.h"

struct AutomatableParameter
{
	ParameterAddress address;
	juce::String name;
};

struct ParameterGroup
{
	juce::String name;
	std::vector<AutomatableParameter> parameters;
};

juce::String describe_pan(float pan);
std::vector<AutomatableParameter> track_parameters(const Project& project, const Track& track);
std::vector<ParameterGroup> effect_parameters(const PluginPool& plugins, const Track& track);
juce::String parameter_name(const Project& project, const PluginPool& plugins, const ParameterAddress& address);
juce::String describe_position(const PluginPool& plugins, const ParameterAddress& address, float position);
float chosen_position(const Project& project, const PluginPool& plugins, const ParameterAddress& address);
