# Voxalibera

Working name for an open-source DAW for Linux, built in C++20 on JUCE 8 with our own engine.

## Build and run

```
./compile.sh                  configures on first use and builds
./run.sh                      runs the last build
./test.sh                     builds and runs the base tests
./run.sh --list-devices       arguments after the options go to the app
./compile.sh --debug          same scripts, debug build in build-debug/ with address and undefined behaviour sanitizers
```

Shared script settings live in `build_options.sh`. Use the `--debug` build when chasing crashes or odd behaviour; sanitizer reports print to the terminal.

Needs `cmake`, `ninja`, `alsa-lib`, `libsystemd` and `pipewire-jack`. JUCE and Catch2 are fetched by CMake.

## Code rules

- No comments in code. If something needs explaining, rename it or split it until it doesn't. Explanations live in this file or in docs, not next to code.
- Formatting is whatever `.clang-format` produces. Run `clang-format -i` on changed files. In short:
  - tabs, no line limit;
  - `{` on the same line for `if`/`for`/`while`/`switch`, on its own line for functions, classes and namespaces;
  - namespace contents indented;
  - constructor initializers on the signature line;
  - lists spanning several lines end with a trailing comma, which keeps the closing `};` on its own line.
- Files and folders: lowercase `snake_case` (`device_session.cpp`).
- One file is one thing someone would look for by name ("where's the recording?", "where's the mixer?"), not one class. A header and its `.cpp` together should land between roughly 50 and 300 lines.
  - Merge into another file when it has a single user and is small (under ~50 lines), when it's plain data that always travels together (the project model), or when it's small building blocks of one screen.
  - Keep separate when it runs on another thread or belongs to another layer, when several places use it, or when merging would pass ~300 lines.
  - Past ~300 lines, split along a natural seam.
  - Folders group files by topic, once a topic has three or more files; a file goes in the folder of what it's about, not of who uses it.
- Types `PascalCase`, functions and variables `snake_case`, constants `UPPER_SNAKE` (in an anonymous namespace at the top of the `.cpp`), enum values `snake_case`. Overrides of JUCE virtuals keep JUCE's names (`paint`, `resized`, `audioDeviceIOCallbackWithContext`).
- Full words, no abbreviations except in math.
- No magic numbers in logic or layout: name them as constants.
- Short functions with guard clauses and early returns, shallow nesting.
- Composition over inheritance. Inherit only from JUCE base classes or thin interfaces.
- Plain `struct` for data, members public by default; `private` only for what would break invariants.
- Dependencies are passed explicitly (constructor references). No singletons, no globals. `AppContext` is the one shared object.
- Settings and saved state are JSON with `kebab-case` keys, written with `juce::File::replaceWithText` (temporary file then rename, so a crash can't leave a half-written file).
- Log notable events with `log_event()` (`core/log.h`), never from the audio thread. The log is `~/.local/state/voxalibera/voxalibera.log`, capped at 1 MB.

## Architecture

A file-by-file map with the most useful functions is in [docs/code.md](docs/code.md). Adding, removing or renaming a file means updating its one line there.

```
source/
  main.cpp     starts the application
  app/         application lifecycle, windows, commands and menus, command-line tools
  ui/          views; read state every frame, call into core/engine on user input
    tracks/ timeline/ automation/ drum_rack/ mixer/ settings/ plugins/   one folder per screen area
    routing/                   the outputs, sends and sources at both ends of the chain
    widgets/                   pieces several screens reuse (meters, overlay, message dialog)
  core/        app state: AppContext, Settings, editors, selection, log
    project/   the song document: model, edits, routing, takes
    saving/    the .vxl format
    session/   the open project's file: save, backups, recovery, cleanup, recent projects
    editing/   what the user does to tracks, routes, effect chains and clips
    automation/   what can be automated, its curves and editing them
    drum_rack/ sounds, patterns and steps
    audio/     talks to the engine and the devices: device session, engine publisher, recorder
    media/     audio files and waveforms
    plugins/   effects: the list of installed plugins, the scanner, running instances
  engine/      audio processing; everything the audio thread touches
    playback/  mixing, gains, automation, drums, metronome
    time/      transport, musical time, grid
    files/     reading and writing audio files, resampling
    plugins/ dsp/   the effect chain, our own effects and their building blocks
  platform/    Linux specifics: ALSA cards and controls, PipeWire (device reservation, client properties), app folders, thread priority
tests/
```

Dependencies only point down: `app -> ui -> core -> engine -> platform`. Nothing outside `platform/` includes ALSA, sd-bus or PipeWire headers.

### Frame loop

`MainWindow` runs a 30 Hz timer, the equivalent of a game loop: `context.update()` first, then the views that need it (the audio settings view while its overlay is open). Views poll state (meters, device starts, active card) instead of subscribing to events. There is no event bus. Anything that must happen regardless of which windows are open (like restoring hardware controls after a device starts) belongs in `core/`, not in a view. Views redraw only when something they show changed, so any state they draw needs a `revision` counter they compare each frame; that includes data arriving from background threads (`peaks.revision` for waveforms built after opening a project).

### Dialogs

Settings and anything else that shouldn't be touched mid-session open as a `ModalOverlay` inside the main window: the window dims, the dialog sits centered, clicks outside it, the menu bar and every shortcut except Quit are blocked, and Escape closes it. No separate OS windows for this, since Wayland compositors decide where windows go. Messages and questions use `MessageDialog` through `MainWindow::show_message`, never `NativeMessageBox`, so they look like the rest of the app.

### Theme

All colours live in `ui/theme.h`; `ThemeLookAndFeel` applies them to every JUCE widget. Views use `theme::` constants instead of their own colours.

### Commands

Keyboard shortcuts always win in the main window: only a text field being typed into may hold keyboard focus there. `MainWindow` takes focus away from any other control (sliders, lists, buttons) each frame, so arrow keys, Space and Enter never get captured by whatever was clicked last. Dialogs in the overlay keep their own focus.

Every user action is a command: an id in `app/commands.h`, one line in the definitions table (name, menu category, default key), a handler in `MainWindow`'s `actions` map, and its place in `main_menu`. `command_state` says when it's available, if not always. Menus, keyboard shortcuts and later a command palette and scripts all go through JUCE's `ApplicationCommandManager`. Help > Keyboard Shortcuts lists every command with a key from the same table, plus the mouse gestures written out in `ui/shortcuts_view.cpp`; a new gesture needs a line there. A command without a handler shows up greyed out, so planned features can sit in the menus before they exist.

### Real-time rules

The audio callback (`AudioEngine::audioDeviceIOCallbackWithContext`) and everything it calls:
- never allocates, locks, logs, or touches files;
- reads settings only through `std::atomic` members (`Passthrough::monitoring`, `Passthrough::routing`);
- publishes results only through atomics (`LevelMeter`, `running_realtime`, `device_starts`).

The UI writes those atomics and saves `Settings`; the engine never sees `Settings`.

### Project model and edits

- `core/project/` holds the model as plain data: `Project` has `Track`s; ids (`TrackId`, later `ClipId`...) are separate types so they can't be mixed up, never reused, and are how everything refers to everything.
- The model is only changed through `EditHistory`: `auto edit = context.edits.begin("Rename Track"); edit.set(id, &Track::name, name);`. Every operation records how to undo itself; everything in one `edit` is one undo step; edits with the same merge key (e.g. `"volume:7"`) within 1.5 s become one step (fader drags).
- Switches that aren't part of the song (metronome, count-in) use `edits.set_without_undo(&Project::field, value)`: saved and marked as a change, but no undo step.
- Adding a property to a track or the project: add the field. It's immediately editable and undoable with `edit.set`, nothing else to write. Structural changes (add/remove things) get one pair of operations in `Edit`, written once.
- Higher-level actions live in editors, which commands and views call: `context.tracks`, `routes` (buses, outputs, sends), `chains` (effects), `clips`, `automation`, `drums`, `patterns` and `steps`. Views never touch the model directly.
- A drum rack is a `Track` with `TrackKind::drum_rack`. Its sounds are `Track`s inside it (`Track::sounds`), so faders, effects, sends and undo work on them like on any track; `find_track` and `chain_owners` include them, `project.tracks` doesn't. Patterns and `PatternClip`s are in ticks, `Clip`s in samples.
- An instrument track is a `Track` with `TrackKind::instrument`: always stereo, no audio input. Its instrument is `Track::instrument`, apart from the effects in `Track::plugins`, so nothing can land before it and it can't be dragged. `plugins_of(track)` gives both; use it wherever every plugin matters (states, automation, files in use).
- Drums play from memory (`SamplePool`), not from mapped files. `core/audio/drum_events` works out every hit of a sound in device samples: pattern clips repeated, swing, a choke as an event that only cuts. `DrumVoices` plays them; it is kept between snapshots, so hits ring through edits and the loop end. A new hit cuts the previous one of the same sound; stopping cuts everything, except in an export. Snapshot `tracks` are `sources_in_order` (sounds included), `buses` are `buses_in_order` (racks first).
- Audio, pattern and MIDI clips share `ClipId` and `selection.clips`, so one selection can hold all of them and `ClipEditor` handles them in one edit. An id is in only one of `find_clip`, `find_pattern_clip` and `find_midi_clip`; `project.has_clip` asks for any.
- A `MidiClip` owns its notes, copies are independent (pattern clips share their pattern). It is a window on them: trim and split only move its edges, a note plays when it starts inside and ends at the clip's end at the latest. Dragging the header changes `velocity_offset`, as it does gain on audio. No fades: an instrument's sound outlives its clip and mixes with the next one's, volume automation does that job.
- Clicking a sound's name plays it through its own chain, also when stopped: `context.audition` pushes the sound's id to `MixRenderer::auditions`.
- Takes work the same for audio and MIDI clips (`lane`, `active`): `core/project/takes` is written once for both. A track has one kind, so positions passed to it are in that kind's units, samples or ticks. Fades at comp edges are only for audio.
- Only audio tracks take audio clips: ask `project.is_audio_track(id)`, not `!is_bus(id)`. Audio and instrument tracks have an input and can be armed (`has_input`). Sounds always play into their rack; `RouteEditor` ignores changes of their output.
- Selection lives in `core/Selection`, outside the model and outside undo.
- Copy, cut, paste, duplicate: `Clipboard` holds copies of clips (not ids) with their track, outside undo. Cut is copy then `remove_selected`. Paste puts them at the playhead on their original tracks; duplicate puts the selection right after its own end, without touching the clipboard. Both select what they added. On a track with takes a clip stands for the whole comp under it: copy and duplicate take every lane in its range with what plays there, delete cuts that range out of every lane, and pasting over takes puts the copies on lanes below them. Lanes left empty are removed.
- `project.revision` and `selection.revision` change with every edit; views compare them each frame and refresh only when they changed. Per-object views (track headers) are kept by id, so they survive reordering and keep their state.

### Project files

- `core/saving/project_file` writes a `Project` as JSON (`.vxl`, kebab-case keys, a `format` number). Reading never refuses a file it can parse: broken tracks or clips are skipped and reported. A newer `format` opens read-only (Save becomes Save As).
- A new field in the model needs a line in `write_*` and `read_*` there, with a default for older files. Bump `PROJECT_FORMAT` only when old versions would misread the file.
- `ProjectSession` owns the file: open replaces the whole `Project` (history and selection cleared, tracks disarmed), save writes with `replaceWithText` and keeps the last 10 copies in `backups/`. Unsaved changes are `project.revision != saved_revision`.
- The first Save As moves the temporary recordings folder into the project; Save As of a saved project copies its `audio/`. "Don't Save" on a never-saved project deletes its temporary folder, and the question says so.
- While a project has a folder, `ProjectRecovery` keeps a `.lock` with our process id in it; a lock whose process isn't a running `voxalibera` means a crash. Autosave runs every 5 minutes when there are changes: the JSON is built on the message thread and written to `autosave/autosave.vxl` on the disk thread, so it never touches the audio thread or the real `.vxl`. Saving or "Don't Save" removes the autosave.
- At startup `ProjectDialogs::check_recovery` offers to reopen a crashed project (restoring its autosave if it's newer than the saved file), then each leftover unsaved session (Recover / Delete / Later). A recovered session without an autosave gets one track per take at the start.
- File > Clean Up Project deletes takes no clip uses, after listing them; it clears the undo history (undo could bring back a clip whose file is gone) and asks to save first so the saved file never points at deleted takes. Closing a saved project with over 100 MB of unused takes hints once, then again after another 100 MB.
- A project's sample rate is the rate of its first recording. In JACK mode `DeviceSession::use_project_rate` asks PipeWire for it (`node.force-rate`) when the card can run it (the UX1 only runs 44.1 kHz); otherwise, and in ALSA mode, clips are resampled in real time.

### Engine snapshots and transport

- `EnginePublisher` notices a new revision once per frame, builds an `EngineSnapshot` (a read-only copy of what the audio thread needs) and publishes it through `SnapshotExchange`: an atomic pointer swap. Replaced snapshots are freed on the message thread once the audio thread has finished a block that started after the swap, never on the audio thread.
- `Transport` takes play/stop/locate from the UI through a `LockFreeQueue` and publishes its state and position through atomics. Positions inside the engine are in samples; `engine/time/musical_time` converts to bars, beats and ticks.
- Loop: the loop range is the time selection, as in Reaper. Dragging on the ruler or on an empty part of the tracks selects it. A click on the ruler clears it and moves the playhead there; a click on an empty part of the tracks only selects the track, so deselecting never moves the playhead, and its edges can be dragged in the ruler. After selecting, the playhead goes to the range start, so playback always enters the loop. It only loops while Loop (L) is on. `Project::loop` is in ticks, so it stays on the bars when the tempo changes. `AppContext::sync_loop` sends it to the transport in device samples, never while recording. `advance` ends a block at the loop end, so the callback renders in segments. It wraps only when the playhead crosses the loop end from before it. Tracks with plugin latency read ahead past the loop end, so their reading wraps first (`MixRenderer::render_track`), and `ReadAhead` wraps as well.

### Recording

- `core/Recorder` runs a take from the message thread: it arms the selected track if nothing is armed, creates one WAV writer per armed track (`juce::AudioFormatWriter::ThreadedWriter` on the `disk_thread`), and hands a `RecordingSession` to the engine through `SnapshotExchange`, so it's only freed after the audio thread is done with it.
- The audio thread only copies input samples into each writer's lock-free buffer and collects waveform peaks into a `LockFreeQueue`; the disk thread writes the files and refreshes the WAV header every couple of seconds, so a crash leaves a valid file.
- Count-in (`project.count_in`, only when starting from a stop): `transport.record(count_in_samples)` moves the playhead one bar back and keeps `record_from` at the start point. Blocks before it are pre-roll: clips play, the metronome clicks even when it's off, and `RecordingSession::write` skips everything before `record_from`, to the sample.
- On stop, `Recorder` waits until the engine has really stopped recording, then adds all takes as clips in one "Record" edit, shifted by the device's reported latency (`source_offset`).
- Recording in a loop writes one continuous file. Each pass becomes a take on its own lane. While recording, the live take shows the pass in progress (`current_pass`).
- MIDI: the same session copies the events of each armed instrument track into a queue, stamped with the samples recorded so far, count-in included (negative). `MidiTake` turns them into notes on the message thread, for the live clip and for the final one. Only notes are kept, no pedal, bend or controllers yet, and nothing is on disk until the recording stops.
- Recorded notes are shifted by the output latency plus one block, since a live key plays one block late. A note up to 1/32 before the start lands on it. Each pass of a loop is a take on its own lane, like audio; a note up to 1/32 before the loop starts again and held over it opens the next pass. Empty passes are dropped. The pass cut by stop has no file to go back to, so it stays as a silent take.
- Takes go to the project's folder; before the first save that's a temporary folder under `~/.local/share/voxalibera/unsaved/`. Files are never deleted silently (see `docs/projects.md`).
- Clip `file` paths are relative to the project folder; never build a `juce::File` from them directly, resolve them against `project.folder`.

### Playback and mixing

- `EnginePublisher` builds each track's playback data for the snapshot: linear gains with pan already applied, whether it's audible (solo resolved here, not on the audio thread), whether it monitors its input (armed tracks do: arming is monitoring), and its clips with their opened files.
- Audio files are memory-mapped (`engine/AudioFile`); the audio thread copies samples straight from mapped memory. `ReadAhead` on the disk thread touches the next seconds of every clip so the pages are in memory before they're played. Starting playback or recording and jumping (`context.locate`) first load the next half second right away (`load_ahead_of`), so the first block never waits for the disk. Recording writes on its own `recording_thread`, so slow reads can't hold up a take.
- `MixRenderer` renders in chunks of up to 2048 samples into preallocated buffers: clips and monitored input per track, then gain and pan, then the master gain. Mono clips on stereo tracks play on both sides; stereo clips on mono tracks are summed while playing (the file stays stereo). Clips are drawn with one waveform per track channel, so they look like what plays.
- Track meters live in `engine.mixer.track_meters`; the publisher gives each track a slot (`publisher.meter_of(id)`).
- Positions in the project (clip start, length, source offset) are samples at the project's rate (`timeline_rate(project, device_rate)`); the transport, the playhead and recording work in device samples. Convert at the edges with `convert_samples`: the publisher for clips, the timeline for the playhead and live takes, the recorder for new clips. Peaks carry their file's rate.
- A clip whose file rate differs from the device plays through `ResamplingKernel` (32-tap windowed sinc, built once per rate ratio on the message thread and shared through the snapshot); matching files keep the direct path. Ratios beyond 4x stay silent, logged and shown in the transport bar (`publisher.mismatched_file_rate()`).

### Buses and sends

- A bus is a `Track` in `Project::buses`: stereo, no input, no clips. It shares gain, pan, mute, solo and effects with tracks, and `find_track` finds it like any other. A group is a bus that its members output to (`context.routes.set_output_to_new_bus`).
- `Track::output` is the master or a bus, `Track::sends` are extra copies to buses, before or after the fader. Buses can feed other buses, never in a circle: `can_route` guards every change and `drop_broken_routes` repairs loaded files.
- Deleting a bus moves what fed it to the bus's own output and removes sends to it, in the same undo step.
- Solo works on routes (`SoloRouting`): a route is heard when something soloed feeds it or it leads to something soloed. Soloing a reverb bus plays only the reverb. Mute also silences pre-fader sends.
- The snapshot holds buses ordered so that each one comes after everything feeding it, each with its own input buffer allocated by the publisher.
- A track reads ahead by its slowest path to the master (`RouteLatencies`); faster routes wait in a `DelayLine`. The publisher keeps delay lines between snapshots, so moving a fader doesn't interrupt them. An armed track's own output is never delayed, so monitoring stays fast.

### Automation

- An `AutomationCurve` (`engine/playback/automation_curve`) is a list of points sorted by position, each with a value and a bend for the way to the next one; two points at one position make a jump. In the model positions are in ticks, like the loop, so they stay on the bars when the tempo changes; the publisher converts them to device samples.
- Curves live with what they automate: `Track::volume_automation` and `pan_automation`, `Send::automation`, `Plugin::automation` by parameter key. Moving or deleting an effect or a send takes its automation along, also through undo. `ParameterAddress` names any of them; read with `automation_of`, change with `edit.set_automation(address, curve)`.
- Volume and sends are in dB, pan from -1 to 1, effect parameters from 0 to 1 along the knob. Changing the range or `centre` of a released parameter would move saved automation. Parameter keys are `BuiltinParameterInfo::key`, or JUCE's parameter ID for VST3 and LV2.
- A curve with points replaces the fader or knob. `BuiltinParameter::value()` is what plays now, `chosen_value()` what the user set and what gets saved. Hosted plugins have only one value, so theirs stays where automation left it.
- `MixRenderer` reads fader curves every 64 samples and ramps between them; `PluginChain` splits blocks for automated effects into 256 samples and calls `follow_automation` before each part. Both use the position of the sound being processed, with latency and the loop accounted for. When stopped, everything follows the playhead.
- Points are joined along the fader or knob, not in dB: the publisher turns levels into fader positions (`curve_of_positions`), the renderer turns them back with `fader_level`. A straight line in a lane is an even fader move.
- Lanes a track shows are in `Track::automation_lanes`, saved with the project and visible when the track is expanded. Lanes of a removed effect or send stay in the list and are skipped (`shown_automation`), so undo brings them back. A parameter with a curve always has a lane, also when it's missing from the list (`all_automation_lanes`); removing a lane deletes its curve. All changes go through `context.automation`; one mouse gesture uses one merge key.
- Buses and the master are hidden in the tracks area until `Project::shows_buses` is on (the row under the last track, or View > Buses and Master). Then they are rows like any other below the tracks, under a divider line, with the same lanes. `shown_tracks` gives the rows in order.
- `context.position_now(address)` is where a fader or knob is at the playhead. Automated controls are disabled and follow it every frame.
- Without automation, faders, mute and solo glide over `RampedGain::GLIDE_SAMPLES`. Those ramps, like the delay lines, are kept between snapshots in `MixState`.

### Export

- File > Export Mix (Ctrl+Shift+E) renders the whole song or the loop range to WAV at the project's rate: 16-bit with TPDF dither, 24-bit or 32-bit float. It runs on its own thread (`MixExport`), so playback and the UI keep going; the dialog stays open with a progress bar and blocks other commands.
- `AppContext::start_export` builds a separate snapshot with `EnginePublisher::build_snapshot`: clips at the project's rate, 128-tap resampling instead of 32, and new plugin instances from `PluginPool::export_chain_for` with the live instances' current state, in non-realtime mode. The audio thread's instances are never touched. They are created and destroyed on the message thread (`take_result` frees them).
- Rendering starts the longest chain latency before zero, so tracks behind latent plugins don't lose their first samples, and continues past the last clip (or the range end, where clips stop) by the longest effect tail. With MIDI notes in the mix it goes on past that while there is sound, up to 30 s, since plugins like Surge report less than their release. Silence at the very end isn't written, gaps between echoes are.
- Written to a temporary file next to the target and renamed at the end, so a cancel or failure leaves no half-written file. The result reports the peak and whether a fixed-point export clipped.

### Plugins

- A track's effects are `Track::plugins` in the model: identity (`format`, `identifier`, name, manufacturer, version), `bypass` and the last stored `state`. `Track::plugins_bypassed` bypasses the whole chain (B, the chain's Bypass button) without touching each effect's own bypass; `PluginPool::chain_for` combines the two. They change through edits like everything else (`context.chains`: `add`, `insert`, `move` within or across tracks, `remove`, `toggle_bypass`; `edit.set(plugin_id, &Plugin::field, value)`). Positions are indexes in the chain; moving to a position counts it after the plugin has left its old place.
- `PluginPool` (`core/plugins/`) owns the running instances, one `PluginProcessor` per `PluginId`, created and prepared on the message thread at the device rate with `MixRenderer::CHUNK_SAMPLES` as the largest block. A plugin that can't be created has no instance: its track plays without it and its data stays in the model. `is_missing(id)` tells that apart from a plugin that simply isn't running yet (no device), when `find_instance` also returns `nullptr`.
- The publisher asks the pool for each track's `PluginChain`. A chain is immutable once built (instances plus bypass flags); the pool hands out the same chain while nothing about it changed and builds a new one when it did, so the audio thread never sees a chain change under it and old chains die with their snapshot. Only the chain's own tail counter changes, on the audio thread.
- When the device rate changes, every instance is retired and recreated at the new rate instead of being prepared again while the audio thread may still be using it. Retiring keeps the instance's state, which is also what brings a plugin back with its sound after undoing its removal.
- A plugin's own settings (its knobs, its preset) live in the instance, not in the model, and are outside undo. Whatever changes them calls `mark_changed()` on the processor (from any thread: it's an atomic counter); each frame `PluginPool::take_changes` notices it and marks the project changed without an undo step, which is what drives the unsaved mark, the save question and autosave. Restoring a state when an instance is created doesn't count as a change.
- Plugin windows: `context.plugins.find_instance(id)` gives the running `PluginProcessor`, `create_editor()` its window contents (the plugin's own editor for VST3/LV2, our component for builtin effects, `nullptr` when there is none). Only on the message thread. Whoever shows it holds the processor's `shared_ptr` declared before the editor, so the editor is destroyed first, and closes the window when `find_instance(id)` no longer returns the same processor (plugin removed, rate change, project replaced).
- Before every save and autosave `PluginPool::store_states` copies the live states into the model. Opening, New and recovery clear the pool, since plugin ids are only unique within one project.
- `engine/plugins/builtin/builtin_plugins.h` lists our own effects (format `builtin`). Each one derives from `BuiltinProcessor` and declares its parameters in the constructor (`drive(add_parameter({.key = "drive", .name = "Drive", .minimum = 0.0f, .maximum = 36.0f, .default_value = 8.0f, .unit = "dB"}))`); the audio thread reads them with `value()` (an atomic) and smooths them itself. Their state is a JSON object by `key`, so a key never changes once released; unknown keys are ignored and missing ones keep their default. They have no editor of their own: `PluginWindows` gives them a `BuiltinEditor`, one knob per parameter in the app's theme. To add one: a file in `engine/plugins/builtin/` and a line in `BUILTIN_PLUGINS`. VST3 and LV2 run through `HostedPlugin` (`engine/plugins/hosted_plugin`), which `PluginPool::create_hosted` makes from the `juce::PluginDescription` that `PluginLibrary::find(plugin)` returns. It asks the plugin for stereo in and out, then mono in and stereo out, then mono; plugins needing more channels are treated as missing. Plugins without their own editor get JUCE's generic one.
- The app scans for new or changed plugins at startup (`scanner.start(false)` in `AppContext`); it runs in the background and the browser shows its progress.
- A track's chain always gets two channels: a mono track copies left to right before its effects, so stereo effects (amp simulators, reverbs) keep their stereo output; pan on a mono track then works on both sides like balance.
- Effects get a `PluginPlayhead` with every block (playing, recording, position in device samples, tempo) for tempo-synced effects.
- In the running `PluginChain` the instrument is the first slot, and the only one that gets notes: `process` takes a `juce::MidiBuffer`, each slot's processor gets its part of it through `receive` just before `process`. The chain doesn't sleep while a key is down. Bypassing the track's effects leaves the instrument on.
- Notes played live: `MidiDevices` opens the inputs and stamps each message with its arrival time, `MidiQueue` takes it to the audio thread, and it plays one block later at the same offset, so timing doesn't jitter with the block size. Each armed instrument track picks the events of its `midi_input` (`MidiInputEvent::reaches`).
- Notes from clips: `core/audio/note_events` lists them in device samples, `PlayedNotes` turns them into note ons and offs. It checks each sounding note against the current list every block, so a deleted, moved or shortened one ends right away, and any jump in position (loop, locate) ends them all. Playback started inside a note doesn't play it, but notes skipped by the latency read-ahead at the start play at once.
- `TrackKeys` (kept between snapshots like the ramps) knows which keys a track holds. Stop, locate, disarm, another input, a new chain, an unplugged keyboard and a full queue all end them with real note offs, since many plugins ignore "all notes off".
- Latency compensation reads ahead instead of delaying: a track whose chain reports latency (`PluginChain::total_latency`, bypassed effects don't count) reads its clips that many samples early, so they leave the chain on time and nothing else in the mix waits. The playhead an effect sees is the position of what it's processing. Monitored input can't be read ahead and simply has the chain's latency.
- `PluginLibrary` holds JUCE's format manager (VST3, LV2) and the list of installed plugins with the blacklist, cached in `~/.cache/voxalibera/plugins.xml`. `search(text, role)` gives the browser our effects or instruments plus installed ones as ready `Plugin` values for `context.chains`.
- `PluginScanner` scans on its own thread. It runs the app binary again as `voxalibera --scan-plugins <format> <list file> <output file>`; that child writes a line before and after each plugin, so when it crashes or stops responding for 30 s the parent knows which plugin did it, blacklists it and starts a new child with the rest. Only new or changed plugins are scanned, unless `start(true)` rescans everything (which also retries the blacklist). Default folders per format plus `plugin-folders` from settings. UI polls `scanner.progress()` and reads `scanner.failures` for the report; when new plugins arrive, plugins that were missing get another try (`PluginPool::retry_missing`).

### Effect chain panel

- Above the mixer (View > Plugin Chain, `V`, or a track's FX button, which selects the track and opens the panel, or closes it when it already shows that track), for the first selected track: where it comes from -> effects -> where it goes, scrolling sideways. Selecting a track elsewhere clears what's selected in the chain.
- The branches at both ends are the routing UI; the mixer only shows it (a line in the output bus's colour). There is no map of the whole network on purpose: you see the selected track or bus and its neighbours, and clicking a neighbour goes there.
- Left: a track's input, or a branch from everything playing into a bus or the master. Right: a branch to the output (its arrow changes it) and one to each send, in the bus's colour. Branches lay themselves out in one column, scrolling when they don't fit. Dragging a send sideways sets its level, right click has pre-fader. With several tracks selected, changing the output and adding a send apply to all of them.
- Mix menu: Group Into New Bus (Ctrl+G) plays the selected tracks through a new bus, Send to New Bus (Ctrl+B) sends copies to one. Creating a bus selects it, since the next step is naming it or adding effects.
- What's selected in the chain lives in `Selection` like tracks and clips: `selection.plugin` (an effect) or `selection.gap` (the wire before position N).
- An effect: click selects, clicking it again opens its window; drag it onto a wire to move it. A wire: click selects it, clicking again or on its `+` opens the effect browser for that place. Enter opens whatever is selected in the chain (otherwise it still returns to start); Delete removes the selected effect and selects the wire where it was. The side menu does the same: Add (at the selected wire, after the selected effect, or at the end), Open, Remove.
- The effect browser is a dialog in the overlay: typing filters, arrows move, Enter or a double click inserts, and the new effect is selected so Enter opens it.
- Plugin windows are the one exception to "no separate OS windows": a plugin's editor is its own window. `PluginWindows` keeps them by `PluginId`, holds the processor so the editor dies first, and closes a window when its instance goes away (removed, rate change, other project).

### Drum rack panel

- In the same place as the effect chain, opening one closes the other: View > Drum Rack, `D`, or creating a rack. It shows the rack of the selected track or sound, otherwise the last one shown.
- The buttons A, B, C in the panel are the rack's patterns. A click shows a pattern, `+` adds a copy of the shown one; both also put it in the selected clips of the rack. Add to Track puts the shown pattern at the start of the playhead's bar, or right after the clips already there, and deselects clips so that choosing the next pattern doesn't change them. Selecting a pattern clip shows its pattern.
- The controls on the right stay on the last selected sound, or the first one.
- Each pattern has its own grid (1/4 to 1/32, with triplets) for placing steps. Notes keep their positions when it changes: a quarter of a row whose notes don't fit the grid keeps showing cells that fit them (`step_cells`), so one pattern can mix grids; like the timeline's grid it isn't undoable. Swing leaves triplets alone.
- Click or drag across steps turns them on or off, dragging one up or down is velocity (the filled height of the step), Shift+click selects them in `selection.steps`; then the controls and Delete work on those steps, not on the sound. Selecting steps keeps the selected clip. Dragging a selected step changes all selected ones.
- With Repeat on, dragging a step splits it into up to 8 even hits. With it off, dragging one hit up or down changes only that hit (`accents`, added to the step's velocity).
- With Offset on, dragging a step sideways plays it up to half a step earlier or later, on top of swing. Its `position` stays on the grid, so its cell doesn't change: the step stays inside it, with a gap on the side it moved away from. A hit never starts before its clip.
- A shorter pattern keeps the notes past its end, they don't play. Whole clips follow the pattern's length as far as the next clip allows.
- The panel's Loop sets the project's loop to the selected clip, or to one of the shown pattern.
- Pattern clips work like audio clips and show notes instead of a waveform: no gestures of their own, an edge only trims, `Ctrl+D` repeats. They have no gain or fades and stay on their rack.
- Pan Kit sets the pan of every sound once, as a starting point to change in the mixer, in one undo step. It goes by the sound's name, then its file's name; the sample itself only orders the toms their names don't (high, low, floor), by pitch, since a floor tom can be the brightest, and places sounds it doesn't recognise (low in the center, higher ones wider, on alternating sides).
- Dropped files become sounds; one file dropped on a sound's name replaces its sample. Dropping on the rack's row in the tracks area works too. Files are copied into the project like any import.

### Piano roll panel

- In the same place as the chain and the drum rack: View > Piano Roll, `P`, or a double click on a MIDI clip. Its top edge can be dragged; the height is kept in settings.
- It shows one clip: the selected one, otherwise the last one shown, or one of the instrument track just selected. Notes outside the clip's edges are greyed out. New Clip adds up to 4 bars at the playhead's bar, after the clip already there and up to the next one.
- It has its own `TimelineViewport`, so ruler, grid, snapping, wheel and following the playhead are the timeline's code. The grid itself is the project's. It follows the playhead only inside the shown clip.
- Gestures are the ones used elsewhere: a click on an empty place adds a note and dragging sets its length, a second click on a note removes it (automation), body moves and edges resize (clips), Shift+click toggles. Shift+drag on an empty place selects with a frame, arrows move notes by a semitone or a grid step, Shift with up and down by an octave.
- A note moves sideways only after 8 pixels, so transposing a recorded note doesn't pull it to the grid.
- Notes have a `NoteId`, unique in their clip and not saved. `selection.notes` keeps the clip selected, and while it isn't empty Delete, copy, cut, duplicate and Esc work on notes. The clipboard holds clips or notes, never both.
- `NoteEditor` holds the selected notes from `begin_gesture` and every change is counted from them, so a drag past a limit and back loses nothing.
- Quantize (`Q`) works only in the shown clip: on the selected notes, or on all that play when none are. It moves starts to the grid by the chosen strength and keeps lengths; a note never leaves the clip.
- A slide (`Shift+S` or the Slide button turns selected notes into slides and back) doesn't play. It pulls the nearest sounding note to its own pitch, its length is the time of the glide, and the note stays there until the next slide or its end. `note_slides` decides who follows whom, for drawing and for playback.
- Our synth bends each note on its own (`VoiceBend`, a private message inside the app). Plugins get pitch wheel, which moves every note of the track, goes back to the centre when the next note starts and only reaches the track's bend range. The range must match the one set in the plugin; the field shows when the plugin has slides and turns orange when one reaches further.
- Velocity lane: a thin bar at the note's start goes to where the mouse is, anywhere along the note, so dragging across paints a fade by hand. It takes the last note started before the mouse, a whole chord unless one of its notes is selected. With several notes selected the others are dimmed and a drag moves all selected by the same amount; a click drops the selection. The bar under the mouse lights its note in the grid, with a line down to it. Notes sound while painted if the song is stopped.
- Keys and clicked notes sound through `context.press_key` / `release_key`, which reach the track's chain also when it isn't armed (`MixRenderer::auditioned_keys`). Notes are silent while the song plays, keys aren't.

### Devices

- Views never change the `AudioDeviceManager` themselves; they call `DeviceSession::choose_*`. Only those user choices are saved, so a fallback device (the saved one is unplugged) is used without overwriting the user's choice.
- **ALSA mode:** `DeviceSession` borrows the card from PipeWire through `org.freedesktop.ReserveDevice1` and hands it back on close. The audio thread promotes itself to `SCHED_FIFO` because JUCE's ALSA backend doesn't.
- **JACK mode (PipeWire):** before JUCE opens its JACK client, `PIPEWIRE_PROPS` sets `node.force-quantum` and, for cards that can't run at 48 kHz, `node.force-rate`. PipeWire drops both when the client disconnects.
- JUCE scans JACK devices only once, so `DeviceSession` rescans after handing a card back, and on the Rescan button.
- Hardware controls (input source, hardware monitor...) are saved per card name and re-applied every time the device starts.

### MIDI inputs

- All inputs are on unless turned off in Settings > MIDI (`disabled-midi-inputs`, by name), so a new keyboard just works. Plugging in and out is noticed while running. Two devices with the same name count as one.
- Without a keyboard: VMPK (Edit > MIDI Connections, output driver ALSA; by default it creates no port), or `aseqsend -p 14:0 "90 3C 64"` (note on) and `"80 3C 00"` (note off) into `Midi Through`, which the app hears like any input.

## Tests

`tests/` holds a few base tests for logic that must never silently break (audio routing, device-to-card matching, PipeWire properties), runnable without audio hardware. Tests for a feature in progress may live there while it's being built and are removed afterwards. Don't grow a large suite that has to be updated alongside every change.

## Known hardware: Line 6 POD Studio UX1

- Driver `snd_usb_toneport`, 44.1 kHz only. Its hardware controls reset to Microphone input and full hardware monitor on every replug; the app re-applies saved values.
- JUCE's ALSA list doesn't show it without an alias; `~/.asoundrc` defines `pcm.ux1` (`type empty`, described as "POD Studio UX1 (direct hardware)").
- `~/.config/wireplumber/wireplumber.conf.d/51-ux1-low-latency.conf` makes it usable through PipeWire: 44.1 kHz, period 128 x 4, headroom 128, forced quantum 128, never paused or suspended. Each value was found by testing; the file explains why.
- Needs a few seconds to settle after plugging in or waking from sleep.
