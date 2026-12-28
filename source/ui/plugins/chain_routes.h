#pragma once

#include "ui/plugins/route_row.h"

#include <vector>

std::vector<RouteEntry> routes_into(const Project& project, const Track& track);
std::vector<RouteEntry> routes_out_of(const Project& project, const Track& track);

void show_input_menu(AppContext& context, TrackId track, juce::Component& target);
void show_output_menu(AppContext& context, TrackId track, juce::Component& target);
void show_add_send_menu(AppContext& context, TrackId track, juce::Component& target);
void show_add_source_menu(AppContext& context, TrackId bus, juce::Component& target);
