#include "app/commands.h"

namespace
{
	const juce::ModifierKeys NO_MODIFIERS;
	const juce::ModifierKeys SHIFT{juce::ModifierKeys::shiftModifier};
	const juce::ModifierKeys CONTROL{juce::ModifierKeys::commandModifier};
	const juce::ModifierKeys CONTROL_SHIFT{juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier};

	const std::vector<CommandDefinition> DEFINITIONS{
		{command::NEW_PROJECT, "New Project", "File", 'n', CONTROL},
		{command::OPEN_PROJECT, "Open Project...", "File", 'o', CONTROL},
		{command::SAVE_PROJECT, "Save", "File", 's', CONTROL},
		{command::SAVE_PROJECT_AS, "Save As...", "File", 's', CONTROL_SHIFT},
		{command::IMPORT_FILE, "Import File...", "File", 'i', CONTROL},
		{command::EXPORT_MIX, "Export Mix...", "File", 'e', CONTROL_SHIFT},
		{command::CLEAN_UP_PROJECT, "Clean Up Project...", "File", 0, NO_MODIFIERS},
		{command::QUIT, "Quit", "File", 'q', CONTROL},
		{command::UNDO, "Undo", "Edit", 'z', CONTROL},
		{command::REDO, "Redo", "Edit", 'z', CONTROL_SHIFT},
		{command::CUT, "Cut", "Edit", 'x', CONTROL},
		{command::COPY, "Copy", "Edit", 'c', CONTROL},
		{command::PASTE, "Paste", "Edit", 'v', CONTROL},
		{command::DUPLICATE, "Duplicate", "Edit", 'd', CONTROL},
		{command::DELETE_SELECTION, "Delete", "Edit", juce::KeyPress::deleteKey, NO_MODIFIERS},
		{command::DESELECT, "Deselect", "Edit", juce::KeyPress::escapeKey, NO_MODIFIERS},
		{command::SPLIT, "Split", "Edit", 'e', CONTROL},
		{command::MOVE_NOTES_UP, "Semitone Up", "Notes", juce::KeyPress::upKey, NO_MODIFIERS},
		{command::MOVE_NOTES_DOWN, "Semitone Down", "Notes", juce::KeyPress::downKey, NO_MODIFIERS},
		{command::MOVE_NOTES_OCTAVE_UP, "Octave Up", "Notes", juce::KeyPress::upKey, SHIFT},
		{command::MOVE_NOTES_OCTAVE_DOWN, "Octave Down", "Notes", juce::KeyPress::downKey, SHIFT},
		{command::MOVE_NOTES_LEFT, "Grid Step Left", "Notes", juce::KeyPress::leftKey, NO_MODIFIERS},
		{command::MOVE_NOTES_RIGHT, "Grid Step Right", "Notes", juce::KeyPress::rightKey, NO_MODIFIERS},
		{command::TOGGLE_SLIDES, "Slide", "Notes", 's', SHIFT},
		{command::QUANTIZE, "Quantize", "Notes", 'q', NO_MODIFIERS},
		{command::TOGGLE_SNAP, "Snap", "Grid", '4', CONTROL},
		{command::ADAPTIVE_GRID, "Adaptive", "Grid", '5', CONTROL},
		{command::TRIPLET_GRID, "Triplets", "Grid", '3', CONTROL},
		{command::FINER_GRID, "Finer", "Grid", '1', CONTROL},
		{command::COARSER_GRID, "Coarser", "Grid", '2', CONTROL},
		{command::NEW_TRACK, "New Track...", "Track", 't', CONTROL},
		{command::ARM_TRACKS, "Arm", "Track", 'r', NO_MODIFIERS},
		{command::EXPAND_TRACKS, "Show Automation and Takes", "Track", 'a', NO_MODIFIERS},
		{command::MOVE_TRACKS_UP, "Move Up", "Track", juce::KeyPress::upKey, CONTROL},
		{command::MOVE_TRACKS_DOWN, "Move Down", "Track", juce::KeyPress::downKey, CONTROL},
		{command::TRACK_SETTINGS, "Track Settings...", "Track", 0, NO_MODIFIERS},
		{command::MUTE_TRACKS, "Mute", "Mix", 'm', NO_MODIFIERS},
		{command::SOLO_TRACKS, "Solo", "Mix", 's', NO_MODIFIERS},
		{command::BYPASS_TRACK_PLUGINS, "Bypass Effects", "Mix", 'b', NO_MODIFIERS},
		{command::GROUP_INTO_BUS, "Group Into New Bus", "Mix", 'g', CONTROL},
		{command::SEND_TO_NEW_BUS, "Send to New Bus", "Mix", 'b', CONTROL},
		{command::NEW_BUS, "New Bus", "Mix", 0, NO_MODIFIERS},
		{command::PLAY_STOP, "Play / Stop", "Transport", juce::KeyPress::spaceKey, NO_MODIFIERS},
		{command::RECORD, "Record", "Transport", 'r', CONTROL},
		{command::RETURN_TO_START, "Return to Start", "Transport", juce::KeyPress::returnKey, NO_MODIFIERS},
		{command::TOGGLE_LOOP, "Loop", "Transport", 'l', NO_MODIFIERS},
		{command::TOGGLE_METRONOME, "Metronome", "Transport", 'k', NO_MODIFIERS},
		{command::TOGGLE_COUNT_IN, "Count-in", "Transport", 'k', SHIFT},
		{command::TOGGLE_MIXER, "Mixer", "View", 'x', NO_MODIFIERS},
		{command::TOGGLE_PLUGIN_CHAIN, "Plugin Chain", "View", 'v', NO_MODIFIERS},
		{command::TOGGLE_DRUM_RACK, "Drum Rack", "View", 'd', NO_MODIFIERS},
		{command::TOGGLE_PIANO_ROLL, "Piano Roll", "View", 'p', NO_MODIFIERS},
		{command::TOGGLE_BUSES, "Buses and Master", "View", 'b', SHIFT},
		{command::AUDIO_SETTINGS, "Audio...", "Settings", ',', CONTROL},
		{command::INTERFACE_SETTINGS, "Interface...", "Settings", 0, NO_MODIFIERS},
		{command::MIDI_SETTINGS, "MIDI...", "Settings", 0, NO_MODIFIERS},
		{command::PLUGIN_SETTINGS, "Plugins...", "Settings", 0, NO_MODIFIERS},
		{command::KEYBOARD_SHORTCUTS, "Keyboard Shortcuts", "Help", '/', CONTROL},
		{command::ABOUT, "About Voxalibera", "Help", 0, NO_MODIFIERS},
	};
}

const std::vector<CommandDefinition>& command_definitions()
{
	return DEFINITIONS;
}

const CommandDefinition* find_command(juce::CommandID id)
{
	for (const auto& definition : DEFINITIONS)
		if (definition.id == id)
			return &definition;

	return nullptr;
}
