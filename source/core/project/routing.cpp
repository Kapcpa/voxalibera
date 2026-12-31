#include "core/project/routing.h"

#include <algorithm>

namespace
{
	bool reaches(const Project& project, TrackId from, TrackId wanted, std::set<TrackId>& visited)
	{
		if (from == wanted)
			return true;

		const auto* track = project.find_track(from);

		if (track == nullptr || from == MASTER_TRACK || !visited.insert(from).second)
			return false;

		return std::ranges::any_of(route_targets(*track), [&](TrackId target) { return reaches(project, target, wanted, visited); });
	}

	void add_after_targets(const Project& project, const Track& bus, std::set<TrackId>& visited, std::vector<const Track*>& targets_first)
	{
		if (!visited.insert(bus.id).second)
			return;

		for (const auto target : route_targets(bus))
			if (project.is_bus(target))
				add_after_targets(project, *project.find_track(target), visited, targets_first);

		targets_first.push_back(&bus);
	}

	void restore_routes(Project& project, Track& track, juce::StringArray& problems)
	{
		const auto* rack = project.find_rack_of(track.id);
		const auto output = std::exchange(track.output, MASTER_TRACK);
		const auto sends = std::exchange(track.sends, {});

		if (rack != nullptr ? output == rack->id : can_route(project, track.id, output))
			track.output = output;
		else
			problems.add("Sent \"" + track.name + "\" to the master, its output bus can't be used");

		for (const auto& send : sends) {
			if (send.bus != MASTER_TRACK && can_route(project, track.id, send.bus) && std::ranges::find(track.sends, send.bus, &Send::bus) == track.sends.end())
				track.sends.push_back(send);
			else
				problems.add("Skipped a broken send on \"" + track.name + "\"");
		}
	}
}

std::vector<TrackId> route_targets(const Track& track)
{
	std::vector<TrackId> targets{track.output};

	for (const auto& send : track.sends)
		targets.push_back(send.bus);

	return targets;
}

bool can_route(const Project& project, TrackId source, TrackId target)
{
	if (target == MASTER_TRACK)
		return true;

	std::set<TrackId> visited;
	return project.is_bus(target) && !reaches(project, target, source, visited);
}

std::vector<const Track*> sources_in_order(const Project& project)
{
	std::vector<const Track*> sources;

	for (const auto& track : project.tracks) {
		if (track.kind != TrackKind::drum_rack)
			sources.push_back(&track);

		for (const auto& sound : track.sounds)
			sources.push_back(&sound);
	}

	return sources;
}

std::vector<const Track*> buses_in_order(const Project& project)
{
	std::set<TrackId> visited;
	std::vector<const Track*> buses;

	for (const auto& bus : project.buses)
		add_after_targets(project, bus, visited, buses);

	for (const auto& track : project.tracks)
		if (track.kind == TrackKind::drum_rack)
			buses.push_back(&track);

	std::ranges::reverse(buses);
	return buses;
}

void drop_broken_routes(Project& project, juce::StringArray& problems)
{
	for (auto& track : project.tracks) {
		restore_routes(project, track, problems);

		for (auto& sound : track.sounds)
			restore_routes(project, sound, problems);
	}

	const auto loaded = project.buses;

	for (auto& bus : project.buses) {
		bus.output = MASTER_TRACK;
		bus.sends.clear();
	}

	for (size_t index = 0; index < loaded.size(); ++index) {
		project.buses[index].output = loaded[index].output;
		project.buses[index].sends = loaded[index].sends;
		restore_routes(project, project.buses[index], problems);
	}
}

SoloRouting::SoloRouting(const Project& project)
{
	const auto buses = buses_in_order(project);

	const auto spread_from = [&](const Track& track) {
		if (track.solo) {
			active = true;
			fed_by_solo.insert(track.id);
		}

		if (fed_by_solo.contains(track.id))
			for (const auto target : route_targets(track))
				fed_by_solo.insert(target);
	};

	for (const auto* source : sources_in_order(project))
		spread_from(*source);

	for (const auto* bus : buses)
		spread_from(*bus);

	for (auto bus = buses.rbegin(); bus != buses.rend(); ++bus)
		if ((*bus)->solo || std::ranges::any_of(route_targets(**bus), [&](TrackId target) { return leads_to_solo.contains(target); }))
			leads_to_solo.insert((*bus)->id);
}

RouteLatencies::RouteLatencies(const Project& project, const ChainLatency& chain_latency)
{
	const auto buses = buses_in_order(project);

	for (auto bus = buses.rbegin(); bus != buses.rend(); ++bus)
		through_bus[(*bus)->id] = chain_latency(**bus) + after(**bus);
}

int RouteLatencies::through(TrackId target) const
{
	const auto found = through_bus.find(target);
	return found == through_bus.end() ? 0 : found->second;
}

int RouteLatencies::after(const Track& track) const
{
	auto longest = 0;

	for (const auto target : route_targets(track))
		longest = std::max(longest, through(target));

	return longest;
}

void detach_bus(const Project& project, Edit& edit, const Track& bus)
{
	const auto id = bus.id;
	const auto next_output = bus.output;

	for (const auto* track : project.chain_owners()) {
		if (track->output == id)
			edit.set(track->id, &Track::output, next_output);

		auto sends = track->sends;

		if (std::erase_if(sends, [id](const Send& send) { return send.bus == id; }) > 0)
			edit.set(track->id, &Track::sends, sends);
	}
}
