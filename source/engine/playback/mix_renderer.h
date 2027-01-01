#pragma once

#include "engine/engine_snapshot.h"
#include "engine/lock_free.h"
#include "engine/playback/levels.h"
#include "engine/time/transport.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <span>

class MixRenderer
{
public:
	static constexpr int CHUNK_SAMPLES = 2048;
	static constexpr size_t MAX_TRACK_METERS = 256;
	static constexpr size_t AUDITION_CAPACITY = 32;
	static constexpr size_t AUDITIONED_KEY_CAPACITY = 128;
	static constexpr int RESAMPLE_SAMPLES = (int) (CHUNK_SAMPLES * ResamplingKernel::MAX_STEP) + ResamplingKernel::MAX_TAPS + 2;

	struct Inputs
	{
		const float* const* channels = nullptr;
		int count = 0;
		std::span<const MidiInputEvent> midi{};
	};

	struct AuditionedKey
	{
		int track = 0;
		int pitch = 0;
		int velocity = 0;
	};

	MixRenderer();

	void render(const EngineSnapshot& snapshot, Inputs inputs, float* const* outputs, int output_count, int sample_count, Transport::Block block, int buffer_offset = 0);

	std::array<LevelMeter, MAX_TRACK_METERS> track_meters;
	LevelMeter master_meter;
	LockFreeQueue<int, AUDITION_CAPACITY> auditions;
	LockFreeQueue<AuditionedKey, AUDITIONED_KEY_CAPACITY> auditioned_keys;

private:
	static void cut_drums(const EngineSnapshot& snapshot);
	void collect_notes(const TrackPlayback& track, Inputs inputs, int offset, int sample_count, Transport::Block block, std::int64_t source_position, int before_loop_end);
	void play_notes(const TrackPlayback& track, int sample_count, Transport::Block block, std::int64_t source_position, int before_loop_end);
	void strike_auditions(const EngineSnapshot& snapshot);
	void take_auditioned_keys();
	void play_auditioned_keys(const TrackPlayback& track);
	void render_chunk(const EngineSnapshot& snapshot, Inputs inputs, int offset, int sample_count, Transport::Block block);
	void render_track(const TrackPlayback& track, Inputs inputs, int offset, int sample_count, Transport::Block block, const EngineSnapshot& snapshot);
	void add_sources(const TrackPlayback& track, std::int64_t position, int sample_count, int destination);
	void render_bus(const BusPlayback& bus, int sample_count, Transport::Block block, const EngineSnapshot& snapshot);
	void process_and_route(const TrackPlayback& track, int sample_count, Transport::Block block, const EngineSnapshot& snapshot, const juce::MidiBuffer* events = nullptr);
	void apply_fader(const TrackPlayback& track, int sample_count, Transport::Block block, int latency);
	void add_to_routes(const TrackPlayback& track, bool pre_fader, int sample_count, Transport::Block block, const EngineSnapshot& snapshot);
	void add_to_route(const RoutePlayback& route, int sample_count, Transport::Block block, int latency, const EngineSnapshot& snapshot);
	void process_master(const EngineSnapshot& snapshot, int sample_count, Transport::Block block);
	void apply_master_fader(const EngineSnapshot& snapshot, int sample_count, Transport::Block block);
	void add_clips(const TrackPlayback& track, std::int64_t position, int sample_count, int destination);
	void add_clip(const TrackPlayback& track, const ClipPlayback& clip, std::int64_t position, int sample_count, int destination);
	void read_clip(const ClipPlayback& clip, std::int64_t from, int count, int destination);
	void read_resampled(const ClipPlayback& clip, std::int64_t from, int count, int destination);
	void add_input(const TrackPlayback& track, Inputs inputs, int offset, int sample_count);
	void write_outputs(float* const* outputs, int output_count, int offset, int sample_count);
	void apply_fades(const ClipPlayback& clip, std::int64_t from, int count, int destination);

	bool was_playing = false;
	bool releases_keys = false;
	std::array<AuditionedKey, AUDITIONED_KEY_CAPACITY> taken_keys{};
	size_t taken_key_count = 0;
	juce::MidiBuffer notes;
	juce::AudioBuffer<float> track_buffer{2, CHUNK_SAMPLES};
	juce::AudioBuffer<float> clip_buffer{2, CHUNK_SAMPLES};
	juce::AudioBuffer<float> route_buffer{2, CHUNK_SAMPLES};
	juce::AudioBuffer<float> master_buffer{2, CHUNK_SAMPLES};
	juce::AudioBuffer<float> resample_buffer{2, RESAMPLE_SAMPLES};
};
