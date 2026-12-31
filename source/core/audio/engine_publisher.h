#pragma once

#include "core/audio/midi_devices.h"
#include "core/media/audio_file_pool.h"
#include "core/media/read_ahead.h"
#include "core/media/sample_pool.h"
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

struct MixState
{
	using RouteKey = std::tuple<TrackId, TrackId, bool>;

	std::map<RouteKey, std::shared_ptr<DelayLine>> delays;
	std::map<RouteKey, std::shared_ptr<RampedGain>> route_ramps;
	std::map<TrackId, std::shared_ptr<StereoRampedGain>> track_ramps;
	std::map<TrackId, std::shared_ptr<LiveKeys>> live_keys;
	std::map<TrackId, std::shared_ptr<DrumVoices>> drum_voices;
	std::shared_ptr<RampedGain> master_ramp = std::make_shared<RampedGain>();
};

struct SnapshotProblems
{
	bool files_missing = false;
	double mismatched_rate = 0.0;
};

class EnginePublisher
{
public:
	EnginePublisher(AudioEngine& engine, const Project& project, AudioFilePool& files, PluginPool& plugins, MidiDevices& midi, ReadAhead& read_ahead);

	void update(double now);
	std::unique_ptr<EngineSnapshot> build_snapshot(double rate, const ChainForTrack& chain_for, int resampler_taps, MixState& state, SnapshotProblems& problems);
	int meter_of(TrackId id) const;
	double mismatched_file_rate() const { return mismatched_rate; }

private:
	void publish(double now);
	TrackPlayback build_track(const Track& track, double rate, const ChainForTrack& chain_for, int resampler_taps, SnapshotProblems& problems);
	void add_drums(TrackPlayback& playback, const Track& rack, const Track& sound, double rate, int resampler_taps, MixState& used, const MixState& state, SnapshotProblems& problems);
	std::shared_ptr<const PitchKernels> pitch_kernels(int taps);
	void add_routes(EngineSnapshot& snapshot, double rate, const std::vector<const Track*>& sources, const std::vector<const Track*>& buses, MixState& state) const;
	AutomationCurve automation_in_samples(const AutomationCurve& curve, double rate) const;
	ChainAutomation chain_automation(const Track& track, const PluginChain* chain, double rate) const;
	bool bus_latency_changed() const;
	std::optional<ClipPlayback> build_clip(const Clip& clip, double rate, int resampler_taps, SnapshotProblems& problems);
	std::shared_ptr<const ResamplingKernel> resampler_for(double step, int taps);
	int assign_meter(TrackId id);
	void forget_removed_tracks();

	AudioEngine& engine;
	const Project& project;
	AudioFilePool& files;
	PluginPool& plugins;
	MidiDevices& midi;
	ReadAhead& read_ahead;
	SamplePool samples;
	std::map<int, std::shared_ptr<const PitchKernels>> drum_kernels;
	int published_revision = -1;
	int published_plugin_revision = 0;
	double published_rate = 0.0;
	bool files_missing = false;
	double mismatched_rate = 0.0;
	double next_retry = 0.0;
	std::map<TrackId, int> meters;
	MixState mix_state;
	std::vector<std::pair<std::shared_ptr<PluginChain>, int>> published_bus_latencies;
	std::set<juce::String> reported_rate_mismatches;
	std::map<std::pair<std::int64_t, int>, std::shared_ptr<const ResamplingKernel>> resamplers;
};
