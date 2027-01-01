#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace command
{
	constexpr juce::CommandID NEW_PROJECT = 1;
	constexpr juce::CommandID OPEN_PROJECT = 2;
	constexpr juce::CommandID SAVE_PROJECT = 3;
	constexpr juce::CommandID SAVE_PROJECT_AS = 4;
	constexpr juce::CommandID QUIT = 5;
	constexpr juce::CommandID CLEAN_UP_PROJECT = 6;
	constexpr juce::CommandID IMPORT_FILE = 7;
	constexpr juce::CommandID EXPORT_MIX = 8;
	constexpr juce::CommandID COPY = 50;
	constexpr juce::CommandID PASTE = 51;
	constexpr juce::CommandID CUT = 52;
	constexpr juce::CommandID DUPLICATE = 53;
	constexpr juce::CommandID DESELECT = 54;
	constexpr juce::CommandID UNDO = 10;
	constexpr juce::CommandID REDO = 11;
	constexpr juce::CommandID SPLIT = 12;
	constexpr juce::CommandID FINER_GRID = 13;
	constexpr juce::CommandID COARSER_GRID = 14;
	constexpr juce::CommandID TRIPLET_GRID = 15;
	constexpr juce::CommandID TOGGLE_SNAP = 16;
	constexpr juce::CommandID ADAPTIVE_GRID = 17;
	constexpr juce::CommandID TOGGLE_MIXER = 20;
	constexpr juce::CommandID TOGGLE_PLUGIN_CHAIN = 21;
	constexpr juce::CommandID TOGGLE_BUSES = 22;
	constexpr juce::CommandID TOGGLE_DRUM_RACK = 23;
	constexpr juce::CommandID TOGGLE_PIANO_ROLL = 34;
	constexpr juce::CommandID TOGGLE_LOOP = 24;
	constexpr juce::CommandID PLAY_STOP = 25;
	constexpr juce::CommandID RETURN_TO_START = 26;
	constexpr juce::CommandID TOGGLE_METRONOME = 27;
	constexpr juce::CommandID RECORD = 28;
	constexpr juce::CommandID TOGGLE_COUNT_IN = 29;
	constexpr juce::CommandID NEW_TRACK = 60;
	constexpr juce::CommandID DELETE_SELECTION = 61;
	constexpr juce::CommandID ARM_TRACKS = 62;
	constexpr juce::CommandID MUTE_TRACKS = 63;
	constexpr juce::CommandID SOLO_TRACKS = 64;
	constexpr juce::CommandID BYPASS_TRACK_PLUGINS = 65;
	constexpr juce::CommandID TRACK_SETTINGS = 66;
	constexpr juce::CommandID MOVE_TRACKS_UP = 67;
	constexpr juce::CommandID MOVE_TRACKS_DOWN = 68;
	constexpr juce::CommandID NEW_BUS = 69;
	constexpr juce::CommandID GROUP_INTO_BUS = 70;
	constexpr juce::CommandID SEND_TO_NEW_BUS = 71;
	constexpr juce::CommandID EXPAND_TRACKS = 72;
	constexpr juce::CommandID MOVE_NOTES_UP = 80;
	constexpr juce::CommandID MOVE_NOTES_DOWN = 81;
	constexpr juce::CommandID MOVE_NOTES_LEFT = 82;
	constexpr juce::CommandID MOVE_NOTES_RIGHT = 83;
	constexpr juce::CommandID MOVE_NOTES_OCTAVE_UP = 84;
	constexpr juce::CommandID MOVE_NOTES_OCTAVE_DOWN = 85;
	constexpr juce::CommandID QUANTIZE = 86;
	constexpr juce::CommandID TOGGLE_SLIDES = 87;
	constexpr juce::CommandID AUDIO_SETTINGS = 30;
	constexpr juce::CommandID INTERFACE_SETTINGS = 31;
	constexpr juce::CommandID PLUGIN_SETTINGS = 32;
	constexpr juce::CommandID MIDI_SETTINGS = 33;
	constexpr juce::CommandID ABOUT = 40;
	constexpr juce::CommandID KEYBOARD_SHORTCUTS = 41;
}

struct CommandDefinition
{
	juce::CommandID id = 0;
	juce::String name;
	juce::String category;
	int key = 0;
	juce::ModifierKeys modifiers;
};

const std::vector<CommandDefinition>& command_definitions();
const CommandDefinition* find_command(juce::CommandID id);
