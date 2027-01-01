# Code map

What lives where in `source/`, and the functions worth knowing. Rules and architecture are in [AGENTS.md](../AGENTS.md); this file is for finding your way around. Layers depend only downwards: `app -> ui -> core -> engine -> platform`.

## app/

Starting the program, windows, commands and menus.

- `application` - the JUCE application: creates the log, theme, `AppContext` and the main window; `--list-devices` prints every audio device JUCE can see; `--scan-plugins` is the plugin scanner's child process.
- `main_window` - the main window; owns commands, the 30 Hz frame loop and the modal overlay. `WindowContent` lays out the menu bar, the main view and the overlay inside it.
- `commands` - every command id with its name, menu and default shortcut.
- `command_state` - which commands are available now, and their changing names and ticks.
- `main_menu` - builds the menu bar from the command table, plus File > Open Recent; `describe_shortcut` turns key presses into readable text (`Ctrl+S`, `Space`).
- `project_dialogs` - New, Open, Save and Save As with their file choosers, the Save / Don't Save / Cancel question, crash and unsaved-session recovery at startup, and Clean Up Project.

`MainWindow::actions` - map from command id to what it does; a command without an entry shows up greyed out.
`describe_shortcut(key)` - text for a shortcut, used by menus.

## core/

Application state. `project/` is the song document, `saving/` its file format, `session/` the open file, `editing/` the actions on tracks and clips, `automation/` curves and their editing, `drum_rack/` sounds and patterns, `audio/` talks to the engine and the devices, `media/` handles audio files and waveforms, `plugins/` effects.

- `app_context` - `AppContext`, the one shared object: settings, engine, devices, project, edits, selection, recorder, project session.
- `clipboard` - copied clips with their tracks, starts relative to the earliest one (a clip on a track with takes brings every take under it); cleared when the project is replaced.
- `editing/track_editor` - `TrackEditor`: add, change settings, delete, rename, reorder, colour, volume, pan, arm, mute, solo.
- `editing/route_editor` - `RouteEditor`: buses, outputs and sends.
- `editing/chain_editor` - `ChainEditor`: add, move, remove and bypass effects, choose a track's instrument.
- `editing/clip_editor` - `ClipEditor`: move the selection in time and across tracks, split, paste, duplicate, delete, gain, fades and trims, for audio and MIDI clips, comp takes, keep the comp.
- `editing/note_editor` - `NoteEditor`: add a MIDI clip, draw, move, resize, quantize, duplicate, paste and delete its notes, change their velocity, turn them into slides.
- `automation/automation_editor` - `AutomationEditor`: adding, moving, bending and deleting automation points, and which lanes a track shows.
- `selection` - which tracks and clips are selected, or the master (for its effect chain); outside undo.
- `settings` - `settings.json`: device, test monitor, hardware controls, extra plugin folders, MIDI inputs turned off.
- `log` - the log file under `~/.local/state/voxalibera/`, and `XrunWatch`, which logs dropouts at most every two seconds.
- `project/model` - the whole project as plain data: `Project` (tempo, tracks, buses, the master, folder, change counter), `Track` (the master is one too, with the id `MASTER_TRACK`, so its effects use the same code as any track's), `Clip`, `Plugin`, the drum rack's `DrumSample`, `Pattern`, `Note` and `PatternClip`, `MidiClip`, the id types, the track colour palette, and the solo rules.
- `project/clip_notes` - the notes of a pattern or MIDI clip for drawing it, a row per sound or pitch; trimmed notes count, so cutting a clip doesn't change its scale.
- `project/routing` - outputs and sends between tracks and buses: allowed routes, bus order, what solo lets through, latency on the way to the master.
- `project/edit_history` - `Edit` and `EditHistory`: every change to the project, with undo and redo.
- `automation/parameter_automation` - `ParameterAddress` (a track's volume, pan or send, or an effect's parameter) and reading and storing the curve behind one, the lanes a track shows, and converting values to fader and knob positions.
- `saving/project_file` - the `.vxl` format: a project to JSON and back; skips broken parts instead of refusing the file.
- `saving/track_json` - tracks, buses and the master with their clips, effects and sends to JSON and back; `saving/automation_json` does curves and shown lanes.
- `saving/drum_rack_json` - the drum rack's samples, patterns and pattern clips to JSON and back; `saving/project_json` has the helpers it shares with `project_file`.
- `project/note_slides` - which note each slide pulls, from what pitch to what.
- `saving/midi_clip_json` - MIDI clips and their notes to JSON and back.
- `project/takes` - take lanes and comping: a new take goes to the lane under everything it covers, comping makes a range play from one lane (splitting clips at its edges, short fades where takes meet); keeping the comp removes the takes that don't play. Lanes show only when a track has more than one. Also copying, deleting and pasting whole comps, and removing empty lanes.
- `session/project_session` - the open project's file: new, open, save, save as (moves or copies the recordings), backups, unsaved changes.
- `session/project_recovery` - the `.lock` file that tells a crash from a clean exit, autosave written on the disk thread, finding crashed projects and leftover unsaved sessions, rebuilding a project from bare takes.
- `session/project_cleanup` - takes no clip uses, deleting them with their waveform caches, and when to hint about them (`~/.local/state/voxalibera/cleanup-hints.json`).
- `session/recent_projects` - the last opened projects, in `~/.local/state/voxalibera/recent.json`.
- `audio/device_session` - opening devices, borrowing them from PipeWire, PipeWire properties for JACK, re-applying saved interface settings (input source, hardware monitor).
- `audio/midi_devices` - `MidiDevices`: opens the MIDI inputs that are on, follows plugging in and out, gives each name a source number for the engine, and knows which ones are active now.
- `audio/engine_publisher` - turns the project into engine snapshots when it changes: solo, gains, pan, opened files, meter slots, project positions converted to device samples, resamplers; `build_snapshot` also builds the export's snapshot at another rate with its own plugin chains.
- `drum_rack/drum_rack_editor` - `DrumRackEditor`: a new rack with its first pattern and clip, new sounds, their sample, tuning, decay, choke group and starting pans. Name, volume, pan, delete go through `TrackEditor` like on any track.
- `drum_rack/kit_panning` - starting pans for a kit: which piece a name means, how bright and how high a sample is, where each sound goes.
- `drum_rack/pattern_editor` - `PatternEditor`: adds patterns, puts them on the track or in the selected clips, trims pattern clips. Moving, copying, splitting and deleting is in `ClipEditor`, together with audio clips.
- `drum_rack/step_editor` - `StepEditor`: turns steps on and off, velocity, repeats and their velocities, offset, settings of the selected steps, the pattern's swing, length and grid; `step_cells` lays out the cells of a row, `playing_position` is where the playhead is in a pattern.
- `drum_rack/sample_import` - copies audio files into the project as new sounds, or as another sample of a sound.
- `audio/drum_events` - the hits and chokes of a drum rack sound in device samples, from its patterns, clips and swing.
- `audio/note_events` - the notes and slides of MIDI clips in device samples.
- `audio/mix_export` - `MixExport`: renders an export snapshot to a WAV file on its own thread (pre-roll for plugin latency, effect tail, instruments ringing out, dither at 16 bit), with progress, cancel and the result.
- `audio/recorder` - runs a recording: arms, creates take files, hands them to the engine, turns them and the played notes into clips.
- `audio/midi_take` - `MidiTake`: recorded MIDI events to a clip, placed where they were heard.
- `plugins/plugin_pool` - the running plugin instances per `PluginId` and each track's `PluginChain`; recreates them on a rate change, keeps the state of removed ones for undo, copies live states into the model before saving; `export_chain_for` makes separate non-realtime instances for an export.
- `automation/automatable_parameters` - what can be automated on a track, with names, and values as text.
- `plugins/plugin_library` - the format manager and the list of installed plugins with the blacklist (`~/.cache/voxalibera/plugins.xml`); search for the browser; `plugin_from(description)` turns a JUCE description into a `Plugin`.
- `plugins/plugin_scanner` - finds and scans plugins on a background thread through a child process (`--scan-plugins`), blacklists the ones that crash or hang, reports progress and failures; also the child's side (`run_plugin_scan`).
- `media/project_folders` - where takes go and how they're named; the temporary folders of unsaved projects.
- `media/audio_import` - imports an audio file as a new track with one clip; WAV is copied into `audio/`, other formats (FLAC, Ogg, MP3, AIFF) are converted to 24-bit WAV there.
- `media/impulse_import` - copies an impulse response for the Cabinet into the project's `impulses/`.
- `media/peaks` - waveform overviews per file for drawing clips (`PeakStore`), and `PeakBuilder`, which builds them on a background thread after opening a project, cached in the project's `cache/` folder.
- `media/sample_pool` - drum samples loaded into memory, shared between snapshots.
- `media/audio_file_pool` - `AudioFilePool` opens each audio file once and shares it between snapshots (reopening a take once it's finished).
- `media/read_ahead` - `ReadAhead`, on the disk thread, loads the next few seconds of every clip into memory before the audio thread needs it.

`context.edits.begin(name, merge_key)` - starts an undoable change; everything until it goes out of scope is one undo step.
`edit.set(id, &Track::field, value)` - changes any track, clip or project field and remembers the old value.
`edit.add_track(track, position)` / `edit.remove_track(id)` / `edit.move_track(id, position)` - adds, removes or moves a track.
`edit.add_bus(bus)` - adds a bus; `remove_track` removes it.
`edit.add_sound(rack, sound, position)` / `edit.add_pattern(rack, pattern, position)` / `edit.remove_pattern(id)` / `edit.add_pattern_clip(rack, clip)` / `edit.remove_pattern_clip(id)` - parts of a drum rack; `remove_track` removes a sound, removing a pattern removes its clips.
`edit.add_clip(track, clip)` / `edit.add_midi_clip(track, clip)` / `edit.remove_clip(id)` / `edit.move_clip(id, track)` - adds, removes or moves a clip to another track.
`edit.add_plugin(track, plugin, position)` / `edit.remove_plugin(id)` / `edit.move_plugin(id, track, position)` - adds, removes or moves an effect, within a chain or to another track.
`edit.set_instrument(track, plugin)` - gives an instrument track its instrument; `remove_plugin` takes it away.
`context.library.search(text, role)` - effects or instruments for the browser, ready to pass to `context.chains.add` / `insert` / `set_instrument`.
`context.scanner.start(rescan_everything)` / `progress()` / `failures` - plugin scanning for the UI.
`context.plugins.find_instance(id)` - the running effect for a plugin in the project, or `nullptr` (missing, or no device yet); `is_missing(id)` tells which.
`context.tracks.add(new_track)` - creates a track below the selected one and selects it.
`context.tracks.move_selected(direction)` - moves the selected tracks one place up (-1) or down (1) as a block, or not at all at an edge.
`context.clips.move_selected(move)` - moves all selected clips by a time and track offset, kept within limits.
`context.start_export(file, bit_depth)` - starts exporting the mix; returns a problem to show, or nothing. `context.exporter.take_result()` gives the result once it's done.
`context.recorder.start()` / `stop()` - starts and stops recording on the armed (or selected) tracks.
`context.tracks.set_volume(id, db)` / `set_pan(id, pan)` - fader and pan, merged into one undo step while dragging.
`context.publisher.meter_of(id)` - which meter in `engine.mixer.track_meters` belongs to a track.
`context.devices.choose_output(name)` (and the other `choose_*`) - changes the device and saves it as the user's choice.
`project.find_track(id)` / `find_clip(id)` / `find_track_of(clip)` - lookups; return `nullptr` when missing.
`context.session.open(file, problems)` / `save()` / `save_as(file)` - project files; `has_unsaved_changes()` compares `project.revision` with the saved one.
`log_event(message)` - writes a timestamped line to the log; never call it from the audio thread.

## engine/

Everything the audio thread touches. Nothing here allocates, locks or touches files on the audio thread.

- `audio_engine` - `AudioEngine`: the audio callback; owns the device manager, transport, metronome, meters and snapshots.
- `engine_snapshot` - `EngineSnapshot`: the read-only copy of the project the audio thread plays from (tracks, clips, gains, the master's effect chain).
- `playback/mix_renderer` - plays clips and monitored inputs through each track's gain and pan into the master, runs the master's effects before its fader, fills the meters. Clips are read ahead by their track's plugin latency plus the master's, so the mix stays on time.
- `playback/delay_line` - `DelayLine`: holds back a route that is faster than the track's slowest one.
- `playback/drum_voices` - `DrumVoices` plays the hits of one sound with pitch, decay and short cuts; `SampleData` is a sample in memory, `PitchKernels` the resampling filters for any pitch.
- `playback/midi_queue` - `MidiQueue`: MIDI messages from the input threads to the audio thread, placed in the block by arrival time.
- `playback/held_keys` - `HeldKeys`: which keys are down, and the events that let them go.
- `playback/note_bends` - glides in samples, as pitch wheel for plugins or a bend per note for our synth.
- `playback/played_notes` - `PlayedNotes`: note ons and offs for a block from the notes of clips.
- `playback/ramped_gain` - `RampedGain`: a gain that glides to a new fader position, or follows automation from step to step.
- `playback/automation_curve` - `AutomationCurve`: points with bends and the value at any position; used by the model in ticks and by the engine in samples.
- `files/resampler` - `ResamplingKernel`: plays a file at another sample rate (windowed sinc, a table per rate ratio; 32 taps in real time, 128 for export).
- `files/audio_file` - a memory-mapped WAV file the audio thread can read from without system calls.
- `playback/levels` - fader decibels to gain, the mono pan law and stereo balance; `LevelMeter`, peak meters filled by the audio thread and read by the UI, and `ReductionMeter`, the same for gain reduction.
- `lock_free` - `SnapshotExchange` swaps snapshots in atomically and frees old ones only after the audio thread is done; `LockFreeQueue` is a fixed-size single-producer single-consumer queue.
- `time/transport` - play, stop, record (with an optional count-in), locate, loop; commands in through a queue, position out through atomics. Blocks end at the loop end.
- `files/recording_session` - the audio thread side of recording: writes inputs into each take's writer, collects peaks and MIDI events; which passes of a looped take become takes.
- `playback/metronome` - a sample-accurate synthesized click.
- `time/musical_time` - samples to bars, beats and ticks and back; time signature parsing.
- `time/musical_grid` - `Grid` (snap, adaptive or a fixed note value, triplets) and its math in ticks: step for a zoom level, snapping (restarts every bar, so odd meters work), lines to draw, names like `1/8T`.
- `playback/passthrough` - the test monitor: input straight to output, bypassing tracks.
- `plugins/plugin_processor` - `PluginProcessor`, what the engine needs from any effect: prepare, process (with a `PluginPlayhead`), state, latency, tail, its editor, and a change counter (`mark_changed()`) for unsaved changes.
- `plugins/plugin_chain` - `PluginChain`: a track's instrument and effects in order with their bypass flags, immutable once built; passes notes to the instrument; sleeps while the input is silent, no key is down and the tails have ended.
- `plugins/builtin/builtin_plugins` - the list of our own effects (format `builtin`) and `create_builtin_plugin(identifier)`.
- `plugins/builtin/builtin_processor` - `BuiltinProcessor`, the base of our effects: parameters declared with `add_parameter` (a list of `choices` makes a switch), read on the audio thread with `value()`, and files (`add_file`, paths relative to the project) saved as JSON by key.
- `plugins/builtin/drive_pedal` - `DrivePedal`, the base of the drives: oversampling, signal in volts, DC blocker; a pedal writes only its circuit.
- `plugins/builtin/overdrive`, `blues_drive`, `distortion`, `fuzz` - drives modelled on the Tube Screamer, Bluesbreaker, Rat and Big Muff circuits.
- `plugins/builtin/noise_gate` - a basic gate with threshold, hold, release and range; goes before the drives.
- `plugins/builtin/graphic_eq` - a seven-band graphic EQ (100 Hz to 6.4 kHz) with an output level.
- `plugins/builtin/parametric_eq` - up to eight bands (bell, shelves, low and high cut) with frequency, gain and Q; a band fades in and out when it's added, removed or changes shape.
- `plugins/builtin/compressor` - a stereo-linked compressor with threshold, ratio, attack, release, knee, makeup and mix; its tail is the release, so it lets go before the chain sleeps.
- `plugins/builtin/limiter` - a lookahead limiter for the master with input gain, ceiling and release: it sees peaks 4 ms early (its latency) and turns down smoothly before them. It limits sample peaks, not true peaks.
- `plugins/builtin/reverb` - an algorithmic reverb: diffusers, then eight delay lines feeding each other through a matrix that keeps their energy, with a slow drift so the tail doesn't ring. Decay is the time to fall by 60 dB, and a longer one isn't louder.
- `plugins/builtin/delay` - echoes in milliseconds or note values of the project's tempo, with feedback, low and high cut inside the loop, and ping-pong.
- `plugins/builtin/synth` - the built-in instrument: four waves, an envelope, a low-pass filter, 16 voices, pitch bend and the sustain pedal.
- `plugins/builtin/cabinet` - two impulse responses (mic A and B) with blend, B alignment and polarity, then low and high cut, resonance and presence. IRs are read on the message thread and handed to the audio thread through a queue.
- `dsp/` - building blocks for our effects: filters (`OnePole` for first order, `Svf` for second order, with `magnitude_db` for drawing the response), diode and rail clipping, envelope follower, note envelope, a delay line readable between samples (`FractionalDelay`), sliding minimum and average, oversampler, impulse response loading.
- `plugins/hosted_plugin` - `HostedPlugin`: a VST3 or LV2 plugin behind `PluginProcessor` (channel layout, playhead, state, change notifications, editor).

`transport.play()` / `stop()` / `record()` / `locate(sample)` - safe to call from the UI; applied at the next audio block.
`snapshots.publish(snapshot)` - hands a new snapshot to the audio thread.
`to_musical_position(sample, tempo, rate)` / `to_sample(position, tempo, rate)` - converts between samples and bars.beats.ticks.

## platform/

Linux specifics. The only place that includes ALSA, sd-bus or PipeWire.

- `alsa_cards` - lists sound cards and matches device names to cards; finds a card's required sample rate and whether it can run a given one.
- `alsa_controls` - reads and writes a card's hardware controls.
- `alsa_midi` - `MidiPortNames`: a MIDI port with its device's name in front, since the port alone can be just "out".
- `pipewire` - borrows a card from PipeWire over D-Bus and gives it back; the properties our JACK client asks PipeWire for (buffer size, sample rate).
- `system` - the app's config, state, data and cache folders (XDG), the program name, process checks, and putting the current thread at real-time priority.

## ui/

Views. They read state every frame and call into `core/` on user input; they never change the project directly.

- `main_view` - the main window's zones: transport bar, tracks area, effect chain or drum rack, mixer.
- `drum_rack/drum_rack_view` - the drum rack panel above the mixer, in the same place as the effect chain: the sounds of the selected (or last shown) rack, adding and replacing samples from a file dialog or by dropping files.
- `drum_rack/pattern_bar` - the panel's header: pattern buttons, `+`, `−`, Repeat, Offset, length, grid, swing, Loop and Add to Track.
- `drum_rack/step_row` - the steps of one sound.
- `drum_rack/step_controls` - pan, tune and decay of the selected steps.
- `drum_rack/knob` - a knob with its name, for both kinds of controls.
- `drum_rack/sound_row` - one sound: name, mute, solo and its steps; a click plays it.
- `drum_rack/sound_controls` - tune, decay and choke group of the selected sound; its volume and pan are on its mixer strip.
- `piano_roll/piano_roll_view` - the panel: picks the clip to show, fits it, New Clip, puts the parts together.
- `piano_roll/note_layout` - where notes and pitches are on screen, what is under the mouse, note colours.
- `piano_roll/note_grid` - the notes and every gesture on them.
- `piano_roll/piano_keys`, `piano_roll/velocity_lane` - the keyboard on the left and the velocities below.
- `piano_roll/key_audition` - holds the one key that sounds while the mouse is down.
- `mixer/mixer_view` - the master strip on the left, then one strip per track (a rack's sounds follow it unless folded) and per bus, scrolling sideways.
- `mixer/fold_button` - the narrow bar right of a rack's strip that folds its sounds.
- `mixer/mixer_strip` - pan, values, fader with meter, FX, mute, solo and a colour name plate; the master keeps the same sections so all faders line up, and has its own FX button; a dot marks automation.
- `shortcuts_view` - the Keyboard Shortcuts dialog: the commands with keys, and the mouse gestures.
- `export_dialog` - the Export Mix dialog: file, format, range (whole song or the loop range), length, progress.
- `transport_bar` - play, stop, record, position (or the count-in beats), tempo, time signature, metronome, count-in, and a warning when clips don't match the device's sample rate.
- `widgets/modal_overlay` - dims the window and shows a dialog in the middle.
- `widgets/message_dialog` - a message with a row of buttons (Save changes, problems, About), shown in the overlay.
- `theme` - all colours, and `ThemeLookAndFeel`, which applies them to every JUCE widget and draws our own faders and knobs.
- `widgets/plugins_button` - the FX button of track headers and mixer strips: lit when the track has effects, orange when they are bypassed.
- `widgets/panel_edge` - the edge that changes a panel's height.
- `widgets/activity_dot` - a dot that lights up while MIDI arrives.
- `widgets/chevron` - the arrow that expands and collapses things.
- `widgets/meter_view` - draws a `LevelMeter`, horizontally with labels (settings) or vertically (mixer).
- `tracks/track_area_view` - the ruler, the + Track button and the list of tracks; scrolling, zoom, following the playhead.
- `tracks/track_list_view` - headers and timeline of the tracks, and of the buses and the master when shown, with their automation lanes; the drop line while a track is dragged to a new place.
- `tracks/track_header` - the name of a track, bus or the master, colour, FX, arm, mute, solo and volume; a chevron at the bottom expands the track to show its take lanes, with their count and Keep Comp, and its automation lanes; it is lit when the track has automation; dragging it moves the track; double-clicking its channels and input opens Track Settings.
- `timeline/timeline_view` - tracks, take lanes, grid, clips, live takes, playhead; clip selection and dragging, comping on take lanes (click a take, or drag over a range); audio files dropped on it become clips, with a preview of where they land. `TimelineViewport` holds the zoom and scroll state shared by ruler and timeline.
- `timeline/timeline_layout` - where everything is on the timeline: zoom and scroll, row heights, time to pixels and back, snapping, what is under a point.
- `timeline/timeline_mouse` - the mouse gestures on the timeline: moving, trimming, fades and gain of clips, selecting time, comping.
- `automation/automation_lane` - one automation curve under its track: click adds a point, drag moves it, Shift+drag bends a line, double-click deletes.
- `automation/automation_lane_header` - what the lane automates, its value now, and a button to delete it.
- `tracks/buses_row` - the button under the last track that shows the buses and the master; its chevron is lit when it hides automation.
- `automation/automation_add_row` - the Add automation button under the lanes of an expanded track.
- `automation/automation_menu` - the menu of everything that can be automated on a track.
- `timeline/ruler_view` - bar numbers, grid ticks, the current grid step and the loop range; click to move the playhead (and clear the range), drag to select a range, drag its edges to change it.
- `timeline/clip_painter` - draws a clip with its waveform (one band per channel) or its notes.
- `tracks/input_choices` - the audio and MIDI inputs a track can record from, for Track Settings and the chain.
- `tracks/track_dialog` - the New Track and Track Settings dialog: name, audio, instrument or drum rack, mono or stereo, input.
- `plugins/plugin_chain_view` - the effect chain panel above the mixer, for the selected track or the master: the chain row in a sideways scroll, the side menu (Add, Open, Remove, Bypass), and the plugin windows.
- `plugins/plugin_chain_row` - the track, its instrument, effect slots, wires with `+` and the branches to its sources and outputs; selecting, opening, dragging effects onto wires.
- `routing/route_column`, `routing/route_row` - a column of connections at either end of the chain, and one connection in it: click goes there, drag sets a send's level, right click for pre-fader.
- `routing/track_routes` - the connections shown for a track, bus or the master, and their menus (input, output, add send, add source).
- `plugins/plugin_slot` - one effect in a chain: name, format or "not available", bypass and remove buttons, selection.
- `plugins/plugin_browser` - the Add Effect and Choose Instrument dialog: search, list, scan progress.
- `plugins/plugin_window` - plugin editor windows, one per effect, closed when the effect's instance goes away.
- `plugins/effect_editor` - `EffectEditor`: the base of our effects' windows, updated every frame.
- `plugins/builtin_editor` - the window contents for our own effects: a title bar, one knob per parameter, and a gain reduction meter for effects that have one (`reduction_meter()`).
- `plugins/effect_controls` - knobs, names, header and panel shared by the windows of our effects.
- `plugins/parametric_eq_editor`, `plugins/eq_graph` - the Parametric Eq window: the curve with its draggable bands, and knobs for the selected one.
- `settings/settings_view` - the settings dialog with its sidebar.
- `settings/audio_page`, `device_picker`, `monitoring_section`, `status_section` - the Audio page.
- `settings/interface_page` - the interface's hardware controls.
- `settings/midi_page` - the MIDI page: connected inputs, on or off, with their activity.
- `settings/plugin_page` - the Plugins page: scanning and extra plugin folders.
- `settings/settings_widgets` - shared pieces for settings pages: layout sizes, the page base class, section labels, sidebar buttons.

`TrackAreaView::update()` - refreshes headers only when the project or selection changed; repaints the timeline while playing.
`paint_clip(graphics, bounds, appearance)` - draws any clip, recorded or live.

## tests/

Base tests for things that must never silently break: musical time, edit history, playback and mixing, the test monitor, device matching, PipeWire properties, the project file, the count-in, resampling, export. Run with `./test.sh`.
