#pragma once

#include "core/audio/device_session.h"
#include "core/audio/engine_publisher.h"
#include "core/audio/midi_devices.h"
#include "core/audio/mix_export.h"
#include "core/audio/recorder.h"
#include "core/automation/automation_editor.h"
#include "core/clipboard.h"
#include "core/drum_rack/drum_rack_editor.h"
#include "core/drum_rack/pattern_editor.h"
#include "core/drum_rack/step_editor.h"
#include "core/editing/chain_editor.h"
#include "core/editing/clip_editor.h"
#include "core/editing/note_editor.h"
#include "core/editing/route_editor.h"
#include "core/editing/track_editor.h"
#include "core/log.h"
#include "core/media/audio_file_pool.h"
#include "core/media/peaks.h"
#include "core/media/read_ahead.h"
#include "core/plugins/plugin_library.h"
#include "core/plugins/plugin_pool.h"
#include "core/plugins/plugin_scanner.h"
#include "core/project/edit_history.h"
#include "core/project/model.h"
#include "core/selection.h"
#include "core/session/project_session.h"
#include "core/settings.h"
#include "engine/audio_engine.h"

struct AppContext
{
	AppContext();
	~AppContext();

	void update();
	void load_ahead_of(std::int64_t sample);
	void toggle_playback();
	void toggle_recording();
	void audition(TrackId sound);
	void press_key(TrackId track, int pitch, float velocity);
	void release_key(TrackId track, int pitch);
	void deselect();
	void delete_selection();
	void remove_selected_plugin();
	void return_to_start();
	void locate(std::int64_t sample);
	void locate_to_tick(std::int64_t tick);
	void toggle_metronome();
	void toggle_count_in();
	void toggle_buses();
	void set_grid(const Grid& grid);
	void set_loop(const LoopRange& loop);
	void toggle_loop();
	void select_loop_range(std::int64_t from_tick, std::int64_t to_tick);
	void clear_loop_range();
	void sync_loop();
	void set_master_volume(float volume_db);
	void set_tempo(double quarter_notes_per_minute);
	void set_time_signature(TimeSignature signature);
	void undo();
	void redo();
	float position_now(const ParameterAddress& address) const;
	double export_rate() const;
	juce::String start_export(const juce::File& file, int bit_depth, bool loop_only = false);

	Settings settings;
	PluginLibrary library;
	juce::TimeSliceThread disk_thread{"Disk"};
	juce::TimeSliceThread recording_thread{"Recording writer"};
	AudioEngine engine;
	DeviceSession devices;
	MidiDevices midi;
	XrunWatch xrun_watch;
	Project project;
	EditHistory edits{project};
	Selection selection;
	Clipboard clipboard;
	TrackEditor tracks{project, edits, selection};
	RouteEditor routes{project, edits, selection};
	ChainEditor chains{project, edits, selection};
	DrumRackEditor drums{project, edits, tracks};
	PatternEditor patterns{project, edits, selection};
	StepEditor steps{project, edits, selection};
	ClipEditor clips{project, edits, selection};
	NoteEditor notes{project, edits, selection};
	AutomationEditor automation{project, edits};
	PeakStore peaks;
	PeakBuilder peak_builder;
	PluginPool plugins{library};
	PluginScanner scanner{library, settings};
	ProjectSession session{engine, devices, project, edits, selection, clipboard, peaks, peak_builder, plugins, disk_thread};
	Recorder recorder{engine, midi, project, edits, selection, peaks, recording_thread};
	AudioFilePool files;
	ReadAhead read_ahead{engine.transport};
	EnginePublisher publisher{engine, project, files, plugins, midi, read_ahead};
	MixExport exporter;
	Transport::Loop sent_loop;
};
