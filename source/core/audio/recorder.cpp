#include "core/audio/recorder.h"

#include "core/log.h"
#include "core/media/project_folders.h"
#include "core/project/takes.h"

#include <cmath>

namespace
{
	constexpr int BITS_PER_SAMPLE = 24;
	constexpr double WRITE_BUFFER_SECONDS = 4.0;
	constexpr double FLUSH_SECONDS = 2.0;
}

Recorder::Recorder(AudioEngine& engine, MidiDevices& midi, Project& project, EditHistory& edits, Selection& selection, PeakStore& peak_store, juce::TimeSliceThread& disk_thread) : engine(engine), midi(midi), project(project), edits(edits), selection(selection), peak_store(peak_store), disk_thread(disk_thread)
{
}

bool Recorder::is_counting_in() const
{
	return state == State::recording && engine.transport.position() < engine.transport.record_from();
}

std::int64_t Recorder::start_sample() const
{
	return session != nullptr ? session->start_sample.load(std::memory_order_acquire) : RecordingSession::NOT_STARTED;
}

RecordedRange Recorder::live_range() const
{
	const auto start = start_sample();

	if (start == RecordingSession::NOT_STARTED)
		return {};

	return current_pass(start, session->recorded.load(std::memory_order_acquire), engine.transport.loop());
}

MidiTakeRange Recorder::midi_range() const
{
	return {start_sample(), session->recorded.load(std::memory_order_acquire), midi_latency(), engine.transport.loop()};
}

std::vector<LiveMidiClip> Recorder::live_midi_clips() const
{
	if (start_sample() == RecordingSession::NOT_STARTED || midi_range().recorded <= midi_range().latency)
		return {};

	std::vector<LiveMidiClip> clips;

	for (const auto& [track, take] : live_midi)
		clips.push_back({track, take.passes(midi_range(), project.tempo, engine.sample_rate.load()).back()});

	return clips;
}

std::vector<TrackId> Recorder::tracks_to_record()
{
	const auto armed_with_input = [&] {
		std::vector<TrackId> ids;

		for (const auto& track : project.tracks)
			if (track.armed && (track.kind == TrackKind::instrument ? track.midi_input.kind != TrackMidiInput::Kind::none : track.input.is_connected()))
				ids.push_back(track.id);

		return ids;
	};

	if (const auto armed = armed_with_input(); !armed.empty() || selection.tracks.empty())
		return armed;

	auto edit = edits.begin("Arm Track");

	for (const auto id : selection.tracks)
		if (project.has_input(id))
			edit.set(id, &Track::armed, true);

	edit.commit();
	return armed_with_input();
}

std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> Recorder::create_writer(const juce::File& file, int channels, double sample_rate)
{
	std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();

	if (stream == nullptr)
		return nullptr;

	const auto options = juce::AudioFormatWriterOptions().withSampleRate(sample_rate).withNumChannels(channels).withBitsPerSample(BITS_PER_SAMPLE);
	auto writer = juce::WavAudioFormat().createWriterFor(stream, options);

	if (writer == nullptr)
		return nullptr;

	auto threaded = std::make_unique<juce::AudioFormatWriter::ThreadedWriter>(writer.release(), disk_thread, (int) (WRITE_BUFFER_SECONDS * sample_rate));
	threaded->setFlushInterval((int) (FLUSH_SECONDS * sample_rate));
	return threaded;
}

std::unique_ptr<RecordingSession> Recorder::create_session(const std::vector<TrackId>& tracks, double sample_rate)
{
	auto new_session = std::make_unique<RecordingSession>();

	for (const auto id : tracks) {
		const auto& track = *project.find_track(id);

		if (track.kind == TrackKind::instrument) {
			live_midi.push_back({id, {}});
			new_session->midi_takes.emplace_back(std::make_unique<MidiRecordingTake>())->source = midi.source_for(track.midi_input);
			continue;
		}

		const auto file = next_take_file(project.folder, track.name);
		auto take = std::make_unique<RecordingTake>();
		take->first_input = track.input.first_channel;
		take->channels = channel_count(track.channels);
		take->writer = create_writer(file, take->channels, sample_rate);

		if (take->writer == nullptr) {
			log_event("Could not create " + file.getFullPathName());
			return nullptr;
		}

		live.push_back({id, file, {RecordingTake::SAMPLES_PER_PEAK, std::vector<std::vector<float>>((size_t) take->channels), sample_rate}});
		new_session->takes.push_back(std::move(take));
	}

	return new_session;
}

void Recorder::start()
{
	const auto sample_rate = engine.sample_rate.load();

	if (state != State::idle || !engine.running.load() || sample_rate <= 0.0)
		return;

	const auto tracks = tracks_to_record();

	if (tracks.empty())
		return;

	if (project.folder == juce::File())
		project.folder = new_unsaved_project_folder();

	if (project.sample_rate <= 0.0)
		project.sample_rate = sample_rate;

	auto new_session = create_session(tracks, sample_rate);

	if (new_session == nullptr) {
		live.clear();
		live_midi.clear();
		return;
	}

	session = new_session.get();
	engine.recording.publish(std::move(new_session));
	engine.transport.record(count_in_samples(sample_rate));
	state = State::recording;
	log_event("Recording " + juce::String((int) tracks.size()) + " track(s) into " + project.folder.getFullPathName());
}

std::int64_t Recorder::count_in_samples(double sample_rate) const
{
	if (!project.count_in || engine.transport.is_playing())
		return 0;

	return std::llround(samples_per_beat(project.tempo, sample_rate) * project.tempo.signature.beats_per_bar);
}

void Recorder::stop()
{
	if (state != State::recording)
		return;

	engine.transport.stop();
	state = State::finishing;
}

void Recorder::update()
{
	collect_peaks();
	collect_notes();

	if (state == State::finishing && (!engine.transport.is_recording() || !engine.running.load()))
		finish();

	engine.recording.release_retired(engine.running.load());
}

void Recorder::collect_peaks()
{
	if (session == nullptr)
		return;

	for (size_t position = 0; position < live.size(); ++position) {
		auto& take = live[position];
		float level = 0.0f;

		while (session->takes[position]->peaks.pop(level)) {
			take.peaks.channels[take.next_channel].push_back(level);
			take.next_channel = (take.next_channel + 1) % take.peaks.channels.size();
		}
	}
}

void Recorder::collect_notes()
{
	if (session == nullptr)
		return;

	RecordedMidiEvent event;

	for (size_t position = 0; position < live_midi.size(); ++position)
		while (session->midi_takes[position]->events.pop(event))
			live_midi[position].take.add(event);
}

std::int64_t Recorder::device_latency() const
{
	auto* device = engine.device_manager.getCurrentAudioDevice();
	return device != nullptr ? device->getInputLatencyInSamples() + device->getOutputLatencyInSamples() : 0;
}

std::int64_t Recorder::midi_latency() const
{
	auto* device = engine.device_manager.getCurrentAudioDevice();
	return device != nullptr ? device->getOutputLatencyInSamples() + device->getCurrentBufferSizeSamples() : 0;
}

void Recorder::finish()
{
	collect_peaks();
	collect_notes();

	if (const auto start = start_sample(); start != RecordingSession::NOT_STARTED) {
		auto edit = edits.begin("Record");
		add_recorded_audio(edit, start);
		add_recorded_midi(edit);
	}

	engine.recording.publish(nullptr);
	session = nullptr;
	live.clear();
	live_midi.clear();
	state = State::idle;
}

template <typename AnyClip>
void Recorder::show_take(Edit& edit, TrackId track, const AnyClip* added)
{
	if (added != nullptr && added->lane > 0 && !project.find_track(track)->expanded)
		edit.set(track, &Track::expanded, true);
}

void Recorder::add_recorded_midi(Edit& edit)
{
	const auto range = midi_range();

	for (size_t position = 0; position < live_midi.size(); ++position) {
		if (const auto dropped = session->midi_takes[position]->dropped.load(); dropped > 0)
			log_event("Recording dropped " + juce::String(dropped) + " MIDI events");

		if (range.recorded <= range.latency)
			continue;

		auto passes = live_midi[position].take.passes(range, project.tempo, engine.sample_rate.load());
		std::erase_if(passes, [](const MidiClip& pass) { return pass.notes.empty(); });

		if (passes.size() == 1)
			passes.front().active = true;

		for (const auto& pass : passes)
			show_take(edit, live_midi[position].track, project.find_midi_clip(add_take(edit, project, live_midi[position].track, pass)));
	}
}

void Recorder::add_recorded_audio(Edit& edit, std::int64_t start)
{
	const auto latency = device_latency();
	const auto device_rate = engine.sample_rate.load();
	const auto timeline = timeline_rate(project, device_rate);

	for (size_t position = 0; position < live.size(); ++position) {
		const auto& take = *session->takes[position];
		const auto written = take.written.load(std::memory_order_acquire);

		if (take.dropped_blocks.load() > 0)
			log_event("Recording dropped " + juce::String(take.dropped_blocks.load()) + " blocks: the disk could not keep up");

		if (written <= latency) {
			if (written == 0)
				live[position].file.deleteFile();

			continue;
		}

		const auto track = live[position].track;
		const auto file = relative_media_path(project.folder, live[position].file);
		peak_store.store(file, std::move(live[position].peaks));

		for (const auto& pass : recorded_passes(start, written, latency, engine.transport.loop())) {
			Clip clip;
			clip.file = file;
			clip.start = convert_samples(pass.start, device_rate, timeline);
			clip.source_offset = convert_samples(pass.source_offset, device_rate, timeline);
			clip.length = convert_samples(pass.length, device_rate, timeline);
			clip.source_length = convert_samples(written, device_rate, timeline);

			show_take(edit, track, project.find_clip(add_take(edit, project, track, clip)));
		}
	}
}
