#pragma once

#include "engine/engine_snapshot.h"
#include "engine/files/recording_session.h"
#include "engine/lock_free.h"
#include "engine/playback/levels.h"
#include "engine/playback/metronome.h"
#include "engine/playback/midi_queue.h"
#include "engine/playback/mix_renderer.h"
#include "engine/playback/passthrough.h"
#include "engine/time/transport.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>

class AudioEngine : public juce::AudioIODeviceCallback
{
public:
	AudioEngine();
	~AudioEngine() override;

	void audioDeviceIOCallbackWithContext(const float* const* inputs, int input_count, float* const* outputs, int output_count, int sample_count, const juce::AudioIODeviceCallbackContext& context) override;
	void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
	void audioDeviceStopped() override;

	juce::AudioDeviceManager device_manager;
	Passthrough passthrough;
	LevelMeter input_meter;
	MidiQueue midi;
	MixRenderer mixer;
	Transport transport;
	SnapshotExchange<const EngineSnapshot> snapshots;
	SnapshotExchange<RecordingSession> recording;
	std::atomic<double> sample_rate{0.0};
	std::atomic<bool> running{false};
	std::atomic<bool> running_realtime{false};
	std::atomic<int> device_starts{0};

private:
	void render_segment(const EngineSnapshot* snapshot, RecordingSession* session, MixRenderer::Inputs inputs, float* const* outputs, int output_count, int offset, const Transport::Block& block);

	std::atomic<bool> audio_thread_prepared{false};
	Metronome metronome;
};
