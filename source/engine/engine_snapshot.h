#pragma once

#include "engine/files/audio_file.h"
#include "engine/files/resampler.h"
#include "engine/playback/automation_curve.h"
#include "engine/playback/delay_line.h"
#include "engine/playback/drum_voices.h"
#include "engine/playback/held_keys.h"
#include "engine/playback/levels.h"
#include "engine/playback/midi_queue.h"
#include "engine/playback/played_notes.h"
#include "engine/playback/ramped_gain.h"
#include "engine/plugins/plugin_chain.h"
#include "engine/time/musical_time.h"

#include <cstdint>
#include <memory>
#include <vector>

constexpr int NO_METER = -1;

struct ClipPlayback
{
	std::shared_ptr<const AudioFile> file;
	std::int64_t start = 0;
	std::int64_t length = 0;
	double file_start = 0.0;
	float gain = 1.0f;
	std::shared_ptr<const ResamplingKernel> resampler;
	std::int64_t fade_in = 0;
	std::int64_t fade_out = 0;

	double file_position(std::int64_t position) const { return file_start + (double) (position - start) * (resampler != nullptr ? resampler->step() : 1.0); }
};

struct RoutePlayback
{
	static constexpr int TO_MASTER = -1;

	int bus = TO_MASTER;
	float gain = 1.0f;
	bool pre_fader = false;
	std::shared_ptr<DelayLine> delay;
	AutomationCurve level = {};
	std::shared_ptr<RampedGain> ramp = std::make_shared<RampedGain>();
};

struct TrackKeys
{
	HeldKeys held;
	HeldKeys auditioned;
	PlayedNotes played;
	int source = NO_MIDI_SOURCE;
	const PluginChain* chain = nullptr;
};

struct TrackPlayback
{
	int meter = NO_METER;
	int channels = 1;
	int first_input = 0;
	bool monitors_input = false;
	int midi_source = NO_MIDI_SOURCE;
	std::shared_ptr<TrackKeys> keys = std::make_shared<TrackKeys>();
	bool audible = true;
	StereoGains gains;
	std::vector<ClipPlayback> clips;
	std::vector<NoteEvent> notes;
	NoteBends bends;
	std::vector<DrumEvent> drum_events;
	std::shared_ptr<DrumVoices> drum_voices;
	DrumEvent audition;
	int sound = 0;
	int instrument_track = 0;
	std::shared_ptr<PluginChain> plugins;
	int latency_after = 0;
	std::vector<RoutePlayback> routes{RoutePlayback{}};
	AutomationCurve volume;
	AutomationCurve pan;
	ChainAutomation effects;
	std::shared_ptr<StereoRampedGain> ramp = std::make_shared<StereoRampedGain>();

	bool plays_live() const { return monitors_input || midi_source != NO_MIDI_SOURCE; }
	int total_latency() const { return latency_after + (plugins != nullptr ? plugins->total_latency() : 0); }
};

struct BusPlayback
{
	TrackPlayback track;
	std::shared_ptr<juce::AudioBuffer<float>> input;
};

struct EngineSnapshot
{
	Tempo tempo;
	bool metronome = false;
	bool drums_ring_after_stop = false;
	float master_gain = 1.0f;
	AutomationCurve master_volume;
	std::shared_ptr<RampedGain> master_ramp = std::make_shared<RampedGain>();
	std::shared_ptr<PluginChain> master_plugins;
	ChainAutomation master_effects;
	std::vector<TrackPlayback> tracks;
	std::vector<BusPlayback> buses;

	int master_latency() const { return master_plugins != nullptr ? master_plugins->total_latency() : 0; }
};
