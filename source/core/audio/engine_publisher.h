#pragma once

#include "core/media/playback_files.h"
#include "core/plugins/plugin_pool.h"
#include "core/project/model.h"
#include "core/project/routing.h"
#include "engine/audio_engine.h"

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <tuple>

using ChainForTrack = std::function<std::shared_ptr<PluginChain>(const Track&)>;

using RouteDelays = std::map<std::tuple<TrackId, TrackId, bool>, std::shared_ptr<DelayLine>>;

struct SnapshotProblems
{
	bool files_missing = false;
	double mismatched_rate = 0.0;
};

class EnginePublisher
{
public:
	EnginePublisher(AudioEngine& engine, const Project& project, AudioFilePool& files, PluginPool& plugins, ReadAhead& read_ahead);

	void update(double now);
	std::unique_ptr<EngineSnapshot> build_snapshot(double rate, const ChainForTrack& chain_for, int resampler_taps, RouteDelays& delays, SnapshotProblems& problems);
	int meter_of(TrackId id) const;
	double mismatched_file_rate() const { return mismatched_rate; }

private:
	void publish(double now);
	TrackPlayback build_track(const Track& track, double rate, const ChainForTrack& chain_for, int resampler_taps, SnapshotProblems& problems);
	void add_routes(EngineSnapshot& snapshot, const std::vector<const Track*>& buses, RouteDelays& delays) const;
	bool bus_latency_changed() const;
	std::optional<ClipPlayback> build_clip(const Clip& clip, double rate, int resampler_taps, SnapshotProblems& problems);
	std::shared_ptr<const ResamplingKernel> resampler_for(double step, int taps);
	int assign_meter(TrackId id);
	void forget_removed_tracks();

	AudioEngine& engine;
	const Project& project;
	AudioFilePool& files;
	PluginPool& plugins;
	ReadAhead& read_ahead;
	int published_revision = -1;
	int published_plugin_revision = 0;
	double published_rate = 0.0;
	bool files_missing = false;
	double mismatched_rate = 0.0;
	double next_retry = 0.0;
	std::map<TrackId, int> meters;
	RouteDelays route_delays;
	std::vector<std::pair<std::shared_ptr<PluginChain>, int>> published_bus_latencies;
	std::set<juce::String> reported_rate_mismatches;
	std::map<std::pair<std::int64_t, int>, std::shared_ptr<const ResamplingKernel>> resamplers;
};
