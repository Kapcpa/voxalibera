#include "core/app_context.h"

#include "core/automation/automatable_parameters.h"

namespace
{
	constexpr double LOAD_SECONDS = 0.5;

	std::int64_t longest_hit(const TrackPlayback& track)
	{
		if (track.drum_voices == nullptr || track.drum_events.empty())
			return 0;

		auto slowest = PitchKernels::MAX_STEP;

		for (const auto& event : track.drum_events)
			if (event.is_hit)
				slowest = std::min(slowest, event.step);

		return (std::int64_t) (track.drum_voices->sample_data()->length / slowest);
	}
}

AppContext::AppContext() : settings(Settings::load()), devices(engine, settings), midi(engine.midi, settings)
{
	engine.passthrough.monitoring = settings.test_monitor;
	engine.passthrough.routing = settings.input_routing;
	disk_thread.addTimeSliceClient(&read_ahead);
	disk_thread.startThread();
	recording_thread.startThread(juce::Thread::Priority::high);
	devices.open();
	scanner.start(false);
}

AppContext::~AppContext()
{
	disk_thread.removeTimeSliceClient(&read_ahead);
}

void AppContext::update()
{
	const auto now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
	devices.update(now);
	midi.update();
	xrun_watch.update(engine.device_manager.getCurrentAudioDevice(), now);
	recorder.update();
	peak_builder.deliver_to(peaks);

	if (scanner.update())
		plugins.retry_missing();

	plugins.use_media_folder(project.folder);

	if (plugins.take_changes())
		edits.mark_changed_without_undo();

	session.update(now);
	publisher.update(now);
	sync_loop();
}

void AppContext::sync_loop()
{
	if (recorder.is_recording())
		return;

	const auto rate = engine.sample_rate.load();
	const Transport::Loop loop{project.loop.enabled, ticks_to_samples(project.loop.start, project.tempo, rate), ticks_to_samples(project.loop.end, project.tempo, rate)};

	if (loop == sent_loop)
		return;

	sent_loop = loop;
	engine.transport.set_loop(loop);

	if (loop.is_active())
		load_ahead_of(loop.start);
}

void AppContext::toggle_playback()
{
	if (recorder.is_recording()) {
		recorder.stop();
		return;
	}

	if (engine.transport.is_playing()) {
		engine.transport.stop();
		return;
	}

	load_ahead_of(engine.transport.position());
	engine.transport.play();
}

void AppContext::toggle_recording()
{
	if (recorder.is_recording()) {
		recorder.stop();
		return;
	}

	load_ahead_of(engine.transport.position() - recorder.count_in_samples(engine.sample_rate.load()));
	recorder.start();
}

void AppContext::audition(TrackId sound)
{
	if (engine.running.load())
		engine.mixer.auditions.push(sound.value);
}

void AppContext::press_key(TrackId track, int pitch, float velocity)
{
	if (engine.running.load())
		engine.mixer.auditioned_keys.push({track.value, pitch, std::clamp(juce::roundToInt(velocity * MidiClip::MAX_VELOCITY), 1, MidiClip::MAX_VELOCITY)});
}

void AppContext::release_key(TrackId track, int pitch)
{
	engine.mixer.auditioned_keys.push({track.value, pitch, 0});
}

void AppContext::deselect()
{
	if (selection.notes.empty())
		selection.deselect_clips();
	else
		selection.clear_notes();
}

void AppContext::delete_selection()
{
	if (!selection.notes.empty()) {
		notes.remove_selected();
		return;
	}

	if (!selection.steps.empty()) {
		steps.remove_selected();
		return;
	}

	if (selection.plugin.is_valid()) {
		remove_selected_plugin();
		return;
	}

	if (!selection.clips.empty())
		clips.remove_selected();
	else
		tracks.remove_selected();
}

void AppContext::remove_selected_plugin()
{
	const auto* track = project.find_track_of(selection.plugin);

	if (track == nullptr)
		return;

	const auto position = is_instrument(*track, selection.plugin) ? 0 : (size_t) (project.find_plugin(selection.plugin) - track->plugins.data());
	chains.remove(selection.plugin);
	selection.select_gap(position);
}

void AppContext::return_to_start()
{
	if (!recorder.is_recording())
		locate(0);
}

void AppContext::locate(std::int64_t sample)
{
	load_ahead_of(sample);
	engine.transport.locate(sample);
}

void AppContext::locate_to_tick(std::int64_t tick)
{
	const auto rate = engine.sample_rate.load();

	if (rate > 0.0)
		locate(ticks_to_samples(tick, project.tempo, rate));
}

void AppContext::load_ahead_of(std::int64_t sample)
{
	read_ahead.load_now(sample, (std::int64_t) (LOAD_SECONDS * engine.sample_rate.load()));
}

void AppContext::toggle_metronome()
{
	edits.set_without_undo(&Project::metronome, !project.metronome);
}

void AppContext::toggle_buses()
{
	edits.set_without_undo(&Project::shows_buses, !project.shows_buses);
}

void AppContext::toggle_count_in()
{
	edits.set_without_undo(&Project::count_in, !project.count_in);
}

void AppContext::set_grid(const Grid& grid)
{
	edits.set_without_undo(&Project::grid, grid);
}

void AppContext::set_loop(const LoopRange& loop)
{
	if (!recorder.is_recording())
		edits.set_without_undo(&Project::loop, loop);
}

void AppContext::toggle_loop()
{
	auto loop = project.loop;
	loop.enabled = !loop.enabled;
	set_loop(loop);
}

void AppContext::select_loop_range(std::int64_t from_tick, std::int64_t to_tick)
{
	set_loop({project.loop.enabled, std::min(from_tick, to_tick), std::max(from_tick, to_tick)});
}

void AppContext::clear_loop_range()
{
	if (project.loop.end > project.loop.start)
		set_loop({project.loop.enabled, 0, 0});
}

void AppContext::set_master_volume(float volume_db)
{
	tracks.set_master_volume(volume_db);
}

void AppContext::set_tempo(double quarter_notes_per_minute)
{
	auto tempo = project.tempo;
	tempo.quarter_notes_per_minute = std::clamp(quarter_notes_per_minute, Project::MIN_TEMPO, Project::MAX_TEMPO);
	edits.begin("Tempo", "tempo").set(&Project::tempo, tempo);
}

void AppContext::set_time_signature(TimeSignature signature)
{
	auto tempo = project.tempo;
	tempo.signature = signature;
	edits.begin("Time Signature").set(&Project::tempo, tempo);
}

void AppContext::undo()
{
	edits.undo();
	selection.forget_missing(project);
}

void AppContext::redo()
{
	edits.redo();
	selection.forget_missing(project);
}

double AppContext::export_rate() const
{
	return timeline_rate(project, engine.sample_rate.load());
}

float AppContext::position_now(const ParameterAddress& address) const
{
	const auto curve = curve_of_positions(address.kind, automation_of(project, address));

	if (curve.is_empty())
		return chosen_position(project, plugins, address);

	return curve.value_at(samples_to_ticks(engine.transport.position(), project.tempo, engine.sample_rate.load()));
}

juce::String AppContext::start_export(const juce::File& file, int bit_depth, bool loop_only)
{
	const auto rate = export_rate();

	if (rate <= 0.0)
		return "The project has no sample rate yet. Open an audio device first.";

	SnapshotProblems problems;
	MixState state;
	auto snapshot = publisher.build_snapshot(rate, [&](const Track& track) { return plugins.export_chain_for(track, rate); }, ResamplingKernel::EXPORT_TAPS, state, problems);

	if (problems.files_missing)
		return "Some clips' audio files are missing, so the export would be incomplete.";

	if (problems.mismatched_rate > 0.0)
		return "Some clips are at " + juce::String(problems.mismatched_rate, 0) + " Hz, too far from the project's " + juce::String(rate, 0) + " Hz to export.";

	snapshot->drums_ring_after_stop = true;

	ExportJob job;
	job.file = file;
	job.sample_rate = rate;
	job.bit_depth = bit_depth;
	job.length = project_end(project, rate);

	if (loop_only) {
		job.start = ticks_to_samples(project.loop.start, project.tempo, rate);
		job.length = ticks_to_samples(project.loop.end, project.tempo, rate) - job.start;
	}

	for (const auto& track : snapshot->tracks) {
		job.pre_roll = std::max<std::int64_t>(job.pre_roll, track.total_latency());

		const auto effects_tail = track.plugins != nullptr ? (std::int64_t) track.plugins->total_tail() : 0;
		job.tail = std::max(job.tail, longest_hit(track) + effects_tail);
	}

	for (const auto& bus : snapshot->buses)
		if (bus.track.plugins != nullptr)
			job.tail += bus.track.plugins->total_tail();

	if (snapshot->master_plugins != nullptr) {
		job.pre_roll += snapshot->master_latency();
		job.tail += snapshot->master_plugins->total_tail();
	}

	job.snapshot = std::move(snapshot);
	exporter.start(std::move(job));
	log_event("Exporting the mix to " + file.getFullPathName());
	return {};
}
