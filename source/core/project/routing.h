#pragma once

#include "core/project/edit_history.h"
#include "core/project/model.h"

#include <functional>
#include <map>
#include <set>
#include <vector>

std::vector<TrackId> route_targets(const Track& track);
bool can_route(const Project& project, TrackId source, TrackId target);
std::vector<const Track*> sources_in_order(const Project& project);
std::vector<const Track*> buses_in_order(const Project& project);
void drop_broken_routes(Project& project, juce::StringArray& problems);

class SoloRouting
{
public:
	explicit SoloRouting(const Project& project);

	bool is_heard(TrackId source, TrackId target) const { return !active || fed_by_solo.contains(source) || leads_to_solo.contains(target); }

private:
	bool active = false;
	std::set<TrackId> fed_by_solo;
	std::set<TrackId> leads_to_solo;
};

class RouteLatencies
{
public:
	using ChainLatency = std::function<int(const Track&)>;

	RouteLatencies(const Project& project, const ChainLatency& chain_latency);

	int through(TrackId target) const;
	int after(const Track& track) const;

private:
	std::map<TrackId, int> through_bus;
};
void detach_bus(const Project& project, Edit& edit, const Track& bus);
