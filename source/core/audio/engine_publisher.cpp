#include "core/audio/engine_publisher.h"

#include "core/audio/drum_events.h"
#include "core/audio/note_events.h"
#include "core/automation/parameter_automation.h"
#include "core/log.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double MISSING_FILE_RETRY_SECONDS = 0.25;
	constexpr std::int64_t ROUNDING_SAMPLES = 2;
	constexpr double STEP_KEY_SCALE = 1.0e9;
	constexpr double MICRO_FADE_SECONDS = 0.003;
	constexpr int BUS_CHANNELS = 2;

	bool same_rate(double first, double second)
	{
		return std::lround(first) == std::lround(second);
	}

	template <typename Key, typename State>
	std::shared_ptr<State> kept_or_new(const std::map<Key, std::shared_ptr<State>>& states, const Key& key)
	{
		const auto found = states.find(key);
		return found != states.end() ? found->second : std::make_shared<State>();
	}
}

EnginePublisher::EnginePublisher(AudioEngine& engine, const Project& project, AudioFilePool& files, PluginPool& plugins, MidiDevices& midi, ReadAhead& read_ahead) : engine(engine), project(project), files(files), plugins(plugins), midi(midi), read_ahead(read_ahead)
{
}

void EnginePublisher::update(double now)
{
	const auto rate = engine.sample_rate.load();
	const auto retry_due = files_missing && now >= next_retry;

	if (project.revision != published_revision || plugins.revision() != published_plugin_revision || !same_rate(rate, published_rate) || bus_latency_changed() || retry_due)
		publish(now);

	engine.snapshots.release_retired(engine.running.load());
}

int EnginePublisher::meter_of(TrackId id) const
{
	const auto found = meters.find(id);
	return found == meters.end() ? NO_METER : found->second;
}

void EnginePublisher::publish(double now)
{
	const auto rate = engine.sample_rate.load();
	SnapshotProblems problems;

	forget_removed_tracks();
	plugins.use_rate(rate);
	plugins.forget_removed(project);

	auto snapshot = build_snapshot(rate, [this](const Track& track) { return plugins.chain_for(track); }, ResamplingKernel::REALTIME_TAPS, mix_state, problems);
	const auto sources = sources_in_order(project);
	std::vector<ReadAheadRegion> regions;

	for (size_t index = 0; index < snapshot->tracks.size(); ++index) {
		auto& track = snapshot->tracks[index];
		track.meter = assign_meter(sources[index]->id);

		for (const auto& clip : track.clips)
			regions.push_back({clip.file, clip.start, clip.length, clip.file_start, clip.resampler != nullptr ? clip.resampler->step() : 1.0});
	}

	const auto buses = buses_in_order(project);
	published_bus_latencies.clear();

	for (size_t index = 0; index < snapshot->buses.size(); ++index) {
		auto& bus = snapshot->buses[index].track;
		bus.meter = assign_meter(buses[index]->id);

		if (bus.plugins != nullptr)
			published_bus_latencies.emplace_back(bus.plugins, bus.plugins->total_latency());
	}

	engine.snapshots.publish(std::move(snapshot));
	samples.forget_unused();
	read_ahead.set_regions(std::move(regions), rate);

	files_missing = problems.files_missing;
	mismatched_rate = problems.mismatched_rate;
	published_revision = project.revision;
	published_plugin_revision = plugins.revision();
	published_rate = rate;
	next_retry = now + MISSING_FILE_RETRY_SECONDS;
}

bool EnginePublisher::bus_latency_changed() const
{
	return std::ranges::any_of(published_bus_latencies, [](const auto& entry) { return entry.first->total_latency() != entry.second; });
}

std::unique_ptr<EngineSnapshot> EnginePublisher::build_snapshot(double rate, const ChainForTrack& chain_for, int resampler_taps, MixState& state, SnapshotProblems& problems)
{
	const auto sources = sources_in_order(project);
	const auto buses = buses_in_order(project);
	MixState drums;

	auto snapshot = std::make_unique<EngineSnapshot>();
	snapshot->tempo = project.tempo;
	snapshot->metronome = project.metronome;
	snapshot->master_volume = automation_in_samples(curve_of_positions(ParameterAddress::Kind::volume, project.master.volume_automation), rate);
	snapshot->master_gain = snapshot->master_volume.is_empty() ? fader_gain(project.master_volume_db) : 1.0f;
	snapshot->master_ramp = state.master_ramp;
	snapshot->master_plugins = chain_for(project.master);
	snapshot->master_effects = chain_automation(project.master, snapshot->master_plugins.get(), rate);

	for (const auto* source : sources) {
		auto& playback = snapshot->tracks.emplace_back(build_track(*source, rate, chain_for, resampler_taps, problems));

		if (const auto* rack = project.find_rack_of(source->id))
			add_drums(playback, *rack, *source, rate, resampler_taps, drums, state, problems);
	}

	for (const auto* bus : buses)
		snapshot->buses.push_back({build_track(*bus, rate, chain_for, resampler_taps, problems), std::make_shared<juce::AudioBuffer<float>>(BUS_CHANNELS, MixRenderer::CHUNK_SAMPLES)});

	add_routes(*snapshot, rate, sources, buses, state);
	state.drum_voices = std::move(drums.drum_voices);
	return snapshot;
}

void EnginePublisher::add_drums(TrackPlayback& playback, const Track& rack, const Track& sound, double rate, int resampler_taps, MixState& used, const MixState& state, SnapshotProblems& problems)
{
	if (rate <= 0.0 || sound.sample.file.isEmpty())
		return;

	const auto sample = samples.get(project.folder.getChildFile(sound.sample.file));

	if (sample == nullptr) {
		problems.files_missing = true;
		return;
	}

	const auto existing = state.drum_voices.find(sound.id);
	const auto reusable = existing != state.drum_voices.end() && existing->second->sample_data() == sample;
	playback.drum_voices = used.drum_voices[sound.id] = reusable ? existing->second : std::make_shared<DrumVoices>(sample, pitch_kernels(resampler_taps));
	playback.sound = sound.id.value;
	playback.audition = audition_of(sound.sample, rate, sample->rate);
	playback.drum_events = drum_events(rack, sound, project.tempo, rate, sample->rate);
}

std::shared_ptr<const PitchKernels> EnginePublisher::pitch_kernels(int taps)
{
	auto& kernels = drum_kernels[taps];

	if (kernels == nullptr)
		kernels = std::make_shared<const PitchKernels>(taps);

	return kernels;
}

void EnginePublisher::add_routes(EngineSnapshot& snapshot, double rate, const std::vector<const Track*>& sources, const std::vector<const Track*>& buses, MixState& state) const
{
	std::map<TrackId, int> bus_indexes;
	std::map<TrackId, int> chain_latencies;

	for (size_t index = 0; index < buses.size(); ++index) {
		const auto& chain = snapshot.buses[index].track.plugins;
		bus_indexes[buses[index]->id] = (int) index;
		chain_latencies[buses[index]->id] = chain != nullptr ? chain->total_latency() : 0;
	}

	const SoloRouting solo(project);
	const RouteLatencies latencies(project, [&](const Track& bus) { return chain_latencies[bus.id]; });
	MixState used;
	used.master_ramp = state.master_ramp;

	const auto delay_for = [&](const MixState::RouteKey& key, int samples) -> std::shared_ptr<DelayLine> {
		if (samples <= 0)
			return nullptr;

		const auto existing = state.delays.find(key);
		const auto reusable = existing != state.delays.end() && existing->second->length() == samples;
		return used.delays[key] = reusable ? existing->second : std::make_shared<DelayLine>(samples);
	};

	const auto connect = [&](const Track& track, TrackPlayback& playback) {
		playback.latency_after = playback.plays_live() ? latencies.through(track.output) : latencies.after(track);
		playback.routes.clear();
		playback.ramp = used.track_ramps[track.id] = kept_or_new(state.track_ramps, track.id);
		playback.keys = used.keys[track.id] = kept_or_new(state.keys, track.id);

		const auto add_route = [&](TrackId target, bool is_send, float level_db, bool pre_fader, const AutomationCurve& automation) {
			const MixState::RouteKey key{track.id, target, is_send};
			RoutePlayback route;
			route.bus = target == MASTER_TRACK ? RoutePlayback::TO_MASTER : bus_indexes.at(target);
			route.level = automation_in_samples(curve_of_positions(ParameterAddress::Kind::send, automation), rate);
			route.gain = track.mute || !solo.is_heard(track.id, target) ? 0.0f : route.level.is_empty() ? fader_gain(level_db)
																										: 1.0f;
			route.pre_fader = pre_fader;
			route.ramp = used.route_ramps[key] = kept_or_new(state.route_ramps, key);
			route.delay = delay_for(key, playback.latency_after - latencies.through(target));
			playback.routes.push_back(std::move(route));
		};

		add_route(track.output, false, 0.0f, false, {});

		for (const auto& send : track.sends)
			add_route(send.bus, true, send.level_db, send.pre_fader, send.automation);

		playback.audible = !track.mute && std::ranges::any_of(route_targets(track), [&](TrackId target) { return solo.is_heard(track.id, target); });
	};

	for (size_t index = 0; index < sources.size(); ++index)
		connect(*sources[index], snapshot.tracks[index]);

	for (size_t index = 0; index < buses.size(); ++index)
		connect(*buses[index], snapshot.buses[index].track);

	state = std::move(used);
}

AutomationCurve EnginePublisher::automation_in_samples(const AutomationCurve& curve, double rate) const
{
	auto converted = curve;

	for (auto& point : converted.points)
		point.position = ticks_to_samples(point.position, project.tempo, rate);

	return converted;
}

ChainAutomation EnginePublisher::chain_automation(const Track& track, const PluginChain* chain, double rate) const
{
	const auto plugins_in_order = plugins_of(track);

	if (chain == nullptr || std::ranges::all_of(plugins_in_order, [](const Plugin* plugin) { return plugin->automation.empty(); }))
		return {};

	ChainAutomation automation;

	for (const auto& slot : chain->slots()) {
		auto& curves = automation.emplace_back();
		const auto plugin = std::ranges::find_if(plugins_in_order, [&](const Plugin* candidate) { return candidate->id == PluginId{slot.plugin_id}; });

		if (plugin == plugins_in_order.end())
			continue;

		for (const auto& [parameter, curve] : (*plugin)->automation)
			if (const auto index = slot.processor->parameter_index(parameter); index != PluginProcessor::NO_PARAMETER)
				curves.push_back({index, automation_in_samples(curve, rate)});
	}

	return automation;
}

TrackPlayback EnginePublisher::build_track(const Track& track, double rate, const ChainForTrack& chain_for, int resampler_taps, SnapshotProblems& problems)
{
	TrackPlayback playback;
	playback.channels = channel_count(track.channels);
	playback.first_input = track.input.first_channel;
	playback.monitors_input = track.armed && track.input.is_connected();
	playback.midi_source = track.armed && track.kind == TrackKind::instrument ? midi.source_for(track.midi_input) : NO_MIDI_SOURCE;

	playback.instrument_track = track.kind == TrackKind::instrument ? track.id.value : 0;

	playback.volume = automation_in_samples(curve_of_positions(ParameterAddress::Kind::volume, track.volume_automation), rate);
	playback.pan = automation_in_samples(track.pan_automation, rate);

	const auto gain = playback.volume.is_empty() ? fader_gain(track.volume_db) : 1.0f;
	const auto pan = playback.pan.is_empty() ? pan_gains(track.pan, playback.channels) : StereoGains{};
	playback.gains = {gain * pan.left, gain * pan.right};

	playback.plugins = chain_for(track);
	playback.effects = chain_automation(track, playback.plugins.get(), rate);

	if (rate > 0.0) {
		playback.notes = note_events(track.midi_clips, project.tempo, rate);
		playback.bends = note_bends(track.midi_clips, project.tempo, rate, bends_by_wheel(track) ? track.bend_range : 0);
	}

	for (const auto& clip : track.clips) {
		if (!clip.active)
			continue;

		if (const auto built = build_clip(clip, rate, resampler_taps, problems))
			playback.clips.push_back(*built);
	}

	return playback;
}

std::optional<ClipPlayback> EnginePublisher::build_clip(const Clip& clip, double rate, int resampler_taps, SnapshotProblems& problems)
{
	if (rate <= 0.0)
		return std::nullopt;

	const auto path = project.folder.getChildFile(clip.file);
	const auto timeline = timeline_rate(project, rate);
	auto file = files.get(path, 0);

	if (file != nullptr)
		file = files.get(path, std::max<std::int64_t>(0, convert_samples(clip.source_offset + clip.length, timeline, file->sample_rate()) - ROUNDING_SAMPLES));

	if (file == nullptr) {
		problems.files_missing = true;
		return std::nullopt;
	}

	const auto file_rate = file->sample_rate();
	const auto step = file_rate / rate;

	if (step > ResamplingKernel::MAX_STEP) {
		problems.mismatched_rate = file_rate;

		if (reported_rate_mismatches.insert(clip.file).second)
			log_event(clip.file + " is at " + juce::String(file_rate, 0) + " Hz, too far from " + juce::String(rate, 0) + " Hz to play");

		return std::nullopt;
	}

	ClipPlayback playback;
	playback.file = file;
	playback.start = convert_samples(clip.start, timeline, rate);
	playback.length = convert_samples(clip.length, timeline, rate);
	playback.file_start = (double) clip.source_offset * file_rate / timeline;
	playback.gain = fader_gain(clip.gain_db);
	playback.resampler = same_rate(file_rate, rate) ? nullptr : resampler_for(step, resampler_taps);

	const auto micro_fade = std::min((std::int64_t) (rate * MICRO_FADE_SECONDS), playback.length / 2);
	playback.fade_in = std::clamp(convert_samples(clip.fade_in, timeline, rate), micro_fade, playback.length - micro_fade);
	playback.fade_out = std::clamp(convert_samples(clip.fade_out, timeline, rate), micro_fade, playback.length - playback.fade_in);
	return playback;
}

std::shared_ptr<const ResamplingKernel> EnginePublisher::resampler_for(double step, int taps)
{
	auto& kernel = resamplers[{std::llround(step * STEP_KEY_SCALE), taps}];

	if (kernel == nullptr)
		kernel = std::make_shared<const ResamplingKernel>(step, taps);

	return kernel;
}

int EnginePublisher::assign_meter(TrackId id)
{
	if (const auto found = meters.find(id); found != meters.end())
		return found->second;

	std::set<int> taken;

	for (const auto& [track, meter] : meters)
		taken.insert(meter);

	for (int meter = 0; meter < (int) MixRenderer::MAX_TRACK_METERS; ++meter)
		if (!taken.contains(meter))
			return meters[id] = meter;

	return NO_METER;
}

void EnginePublisher::forget_removed_tracks()
{
	std::erase_if(meters, [&](const auto& entry) { return project.find_track(entry.first) == nullptr; });
}
