#pragma once

#include "core/audio/midi_devices.h"
#include "core/audio/midi_take.h"
#include "core/media/peaks.h"
#include "core/project/edit_history.h"
#include "core/selection.h"
#include "engine/audio_engine.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <memory>
#include <vector>

struct LiveTake
{
	TrackId track;
	juce::File file;
	Peaks peaks;
	size_t next_channel = 0;
};

struct LiveMidiTake
{
	TrackId track;
	MidiTake take;
};

struct LiveMidiClip
{
	TrackId track;
	MidiClip clip;
};

class Recorder
{
public:
	Recorder(AudioEngine& engine, MidiDevices& midi, Project& project, EditHistory& edits, Selection& selection, PeakStore& peak_store, juce::TimeSliceThread& disk_thread);

	void start();
	void stop();
	void update();

	bool is_recording() const { return state != State::idle; }
	bool is_counting_in() const;
	std::int64_t count_in_samples(double sample_rate) const;
	std::int64_t start_sample() const;
	RecordedRange live_range() const;
	const std::vector<LiveTake>& live_takes() const { return live; }
	std::vector<LiveMidiClip> live_midi_clips() const;

private:
	enum class State
	{
		idle,
		recording,
		finishing,
	};

	std::vector<TrackId> tracks_to_record();
	std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> create_writer(const juce::File& file, int channels, double sample_rate);
	std::unique_ptr<RecordingSession> create_session(const std::vector<TrackId>& tracks, double sample_rate);
	void collect_peaks();
	void collect_notes();
	void finish();
	void add_recorded_audio(Edit& edit, std::int64_t start);
	void add_recorded_midi(Edit& edit);

	template <typename AnyClip>
	void show_take(Edit& edit, TrackId track, const AnyClip* added);

	MidiTakeRange midi_range() const;
	std::int64_t device_latency() const;
	std::int64_t midi_latency() const;

	AudioEngine& engine;
	MidiDevices& midi;
	Project& project;
	EditHistory& edits;
	Selection& selection;
	PeakStore& peak_store;
	juce::TimeSliceThread& disk_thread;
	State state = State::idle;
	RecordingSession* session = nullptr;
	std::vector<LiveTake> live;
	std::vector<LiveMidiTake> live_midi;
};
