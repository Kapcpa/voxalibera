# Plan

Rough development plan. Each milestone ends with something usable, so the app is worth opening at every step.

## Where we are

Milestones 1 to 5 are done: recording and playback of mono and stereo tracks, timeline, mixer, projects with autosave and crash recovery, VST3 and LV2 effect chains with latency compensation (on tracks and the master), audio import, clip editing (trim, split, fades, gain, copy and paste across tracks), grid and loop, take lanes with comping, reordering tracks, exporting the mix to WAV, buses, groups and sends, automation, and our own reverb, delay, compressor, limiter and EQs, and the drum rack. Of milestone 6 (MIDI), instrument tracks, MIDI input, clips, recording and the piano roll are done; takes come after the first release.

## Architecture to settle before milestone 1

Short design notes, decided once and then followed everywhere.

### Threads

| Thread | Does | Never does |
|---|---|---|
| Message (UI) | owns the project model, runs commands and undo, builds engine snapshots, saves | blocks on audio or disk |
| Audio | renders the current engine snapshot | allocates, locks, logs, touches files |
| Disk read | reads audio files ahead of the playhead into ring buffers | touches the model |
| Disk write | writes recorded audio from ring buffers to files | touches the model |
| Plugin scanner | runs the app binary as a separate process (`--scan-plugins`), so a crashing plugin can't take the app down | |

### Project model (`core/`)

- `Project` holds `Track`s; a track holds `Clip`s; a clip references a media file plus a range. Takes are clips on the same track in separate lanes.
- A track is created as **mono** or **stereo**. Mono tracks record one input channel and play it on both sides, placed by the pan control. Stereo tracks record two channels.
- Plain structs with stable ids, owned by the message thread. Nothing in the model is touched by the audio thread.
- Every change is a command (`add_track`, `move_clip`, `set_volume`...) that knows how to undo itself. Views call commands, never mutate the model directly.
- The model keeps a change counter; views redraw when it changes (polling, as everywhere else).

### Engine (`engine/`)

- After a model change, the message thread compiles an **engine snapshot**: a flat, read-only description of what to play (tracks, clips with sample positions, gains, routing).
- The snapshot is handed to the audio thread through an atomic pointer swap. The old one is released later on the message thread, never on the audio thread.
- Transport commands (play, stop, record, locate) go through a lock-free queue; the audio thread publishes position and state through atomics.
- Time inside the engine is in samples. Bars and beats exist only in the model and UI, through a tempo map (constant tempo first).
- Latency compensation and multi-core rendering are designed into the snapshot format from the start, even if the first version renders on one thread.

### Recording

- The audio thread copies armed inputs into lock-free ring buffers; the disk write thread turns them into WAV files in the project's `audio/` folder.
- Recorded clips are placed compensating for the device's reported input and output latency, so takes line up with what was heard.
- Monitoring follows the armed track: arming a track means hearing its input through that track's own effect chain; arming a different track switches to its chain. The global monitoring switch in settings is temporary (it may stay as a test or direct monitor).

### Project files

Full design: [projects.md](projects.md). Where the installed app and the user's files live: [distribution.md](distribution.md).

- A project is a folder: `<name>.vxl` (readable JSON, kebab-case keys) plus `audio/`, `backups/`, `autosave/`, `cache/`.
- Saving uses temporary-file-then-rename (already the rule). Autosave every 5 minutes to `autosave/autosave.vxl`, written off the message thread; a `.lock` file detects crashes.
- Opening never fails because something is missing: missing audio files and plugins become placeholders that keep their data.

### Plugins (milestone 2, but shapes the engine)

- VST3 and LV2 through JUCE, CLAP later with our own host code.
- Scanning in a separate process with a blacklist and a readable report.
- Every plugin parameter, track volume, pan and send is addressed the same way (`ParameterAddress`), which automation, macros and controllers will all use.

## Milestones

### 1. Record a take

The core loop: arm a track, record, hear it back, record again.

- Transport bar: play, stop, record, return to start, position (bars:beats and time), tempo, metronome toggle with count-in.
- Constant tempo and time signature; the ruler shows bars and beats.
- Audio tracks, mono or stereo: add, remove, rename, color; header with arm, monitor, mute, solo, volume.
- Recording to WAV, with latency-compensated placement.
- Playback of recorded clips from disk.
- Timeline: ruler, track lanes, clips with waveforms, playhead, click to set position, scroll and zoom.
- Select, move and delete clips, so a bad take can be thrown away or nudged before full editing exists.
- Mixer: one strip per track with volume, pan, mute, solo, meter, plus a master strip.
- New, open, save, save as, recent projects. Undo and redo for everything above.

### 2. Effects

- Plugin hosting (VST3, LV2), scanner process, plugin browser with search.
- Insert chains per track, in a new design (not Logic's sidebar). Ideas to try: the chain expanding under the track header, a chain row in the mixer strip, a dedicated chain view in the bottom panel.
- Plugin windows, bypass per effect and per chain, a default window for our own effects.
- Latency compensation across tracks: tracks whose chains report less latency are delayed to line up with the slowest one.
- Monitoring through effects while recording (amp simulators for guitar).
- Track settings editable after creation: input (recovered tracks start with none), mono/stereo where it makes sense.
- CPU: effect chains run per track inside `MixRenderer::render_track` (after clips and input, before volume and pan), and sleep when the track is silent and their tail has ended. Further strategies are under Later.

### 3. Edit and arrange

- Import audio files as clips (drag and drop or File > Import), copied into the project's `audio/` folder.
- Trim, split, duplicate clips; fades and clip gain.
- Snap and grid, loop range.
- Takes: cycle recording into take lanes, pick or swipe-comp the best parts.
- Selection across tracks, copy and paste.
- Export the mix to WAV.
- Effect chain on the master.
- Reorder tracks.

### 4. Mix

Everything needed to finish a mix of recorded tracks without leaving the app.

- Sends, buses, groups; latency compensation extended to all of them.
- Automation lanes for volume, pan, sends and any effect parameter, curve editing.
- Our own reverb, delay, compressor and limiter.

### 5. Beats

Drums from your own samples. FL's grid of steps, worked like a drum machine: the pattern loops and every change is heard right away. Nothing is recorded, clicking a step or turning a knob is an ordinary edit.

- Drum rack track: a second kind of track next to audio. In the mixer it is the group bus of its sounds.
- Each sound is a sample with tuning, decay and a choke group (a closed hat cuts the open one), played by one note number. It has its own mixer strip (volume, pan, effects, sends) right after the rack's; the strips fold away.
- Patterns are named A, B, C... and belong to the rack. A clip on the timeline says which one plays, so changing A changes it everywhere; a copy of A becomes a new pattern. A new rack starts with a clip of A.
- Patterns hold notes in ticks: position, length, pitch, velocity, and changes to tune, pan and decay for one hit. A piano roll later is another view of the same notes.
- Drum rack view, a bottom panel: the patterns, their length and swing, a row of steps per sound, and knobs of the selected sound. Click a step to switch it, drag sideways to paint, drag up or down for velocity; with steps selected (Shift+click) the knobs change only them. Loop puts the loop range around the selected clip.
- In the tracks area the rack is one track. Automation of its sounds is in the rack's lanes, not among the buses.

Later: step probability, rolls, a length per sound, recording from pads, one built-in kit in the style of the analog drum machines (only if it sounds right).

### 6. MIDI

- MIDI input devices and recording, so a keyboard or pad controller plays any instrument track.
- Piano roll with velocity, quantize, basic transforms.
- Hosted instrument plugins (VST3, LV2).
- Takes and comping for MIDI as well.

### 7. Control

- Macros and modulators (LFO, envelope follower) on any parameter.
- MIDI controller mapping.

### 8. Ready for users

- Key remapping UI and command palette.
- A proper notification system for errors and warnings (non-blocking, with details on demand) instead of the plain message dialog and the transport bar note.
- Plugin crash isolation report.
- Packaging (AUR, Flatpak or AppImage), a website.

### Later

CPU strategies, in order of need: freeze (render a track with its effects to a file in the background and play that instead, until it's unfrozen), spreading independent tracks across processor cores, anticipative processing (render tracks that aren't live ahead of time on worker threads, keeping only live tracks at low latency).

Writing automation from faders and knobs (write, touch, latch), presets for effects (a plugin's state as a file, factory presets for our own).

More built-in instruments, after Windows and the first release:

- A bigger synth next to the simple one: two oscillators with unison, sub and noise, FM between them, a filter with its own envelope for each note, two LFOs, a few modulation slots, mono and glide. About 40-50 parameters in one window, not a rival to Surge.
- Its presets, own and factory, kept the same way as the effects' ones.
- A sampler: any file played across the keys.

Clip launcher (session grid), CLAP, out-of-process plugin sandboxing, time-stretch (Rubber Band), stem separation (offline, open models), DAWproject import/export, scripting (Lua), tempo changes and time-signature changes, video.

## Good first contributions

Self-contained and not urgent, each fits one pull request. Say in an issue which one you're taking.

- **Mix to mono:** play a stereo clip as mono, as a clip setting read by `MixRenderer` (no new file).
- **Channel operations on clips:** left only, right only, swap.
- **Export to FLAC and MP3** next to WAV (`core/audio/mix_export`).
- **Markers:** named positions on the ruler, saved under `markers` in the project file ([projects.md](projects.md)).
- **Themes:** all colours are in `ui/theme.h`; make them switchable and add a light theme or two.
- **Our own effects:** modulation (chorus, flanger, phaser), pitch shifter. Building blocks are in `engine/dsp/`, existing effects in `engine/plugins/builtin/`.
- **AUR package:** a PKGBUILD that builds a tagged release.
