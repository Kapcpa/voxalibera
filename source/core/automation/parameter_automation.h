#pragma once

#include "core/project/model.h"

AutomationCurve automation_of(const Project& project, const ParameterAddress& address);
bool can_automate(const Project& project, const ParameterAddress& address);
void store_automation(Project& project, const ParameterAddress& address, const AutomationCurve& curve);

bool belongs_to(const ParameterAddress& address, const Track& track);
std::vector<ParameterAddress> automated_parameters(const Track& track);
std::vector<ParameterAddress> all_automation_lanes(const Track& track);
std::vector<ParameterAddress> shown_automation(const Track& track);

float position_of_value(ParameterAddress::Kind kind, float value);
float value_at_position(ParameterAddress::Kind kind, float position);
AutomationCurve curve_of_positions(ParameterAddress::Kind kind, AutomationCurve curve);
