#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <vector>

class TrackDialog : public juce::Component
{
public:
	explicit TrackDialog(AppContext& context);

	void prepare_new();
	void prepare_edit(TrackId id);
	void resized() override;

	std::function<void()> on_finished;
	std::function<void()> on_rack_added;
	std::function<void(TrackId)> on_instrument_track_added;

private:
	struct Row
	{
		juce::Label label;
		juce::Component* field = nullptr;
	};

	void show(const juce::String& track_name, TrackChannels track_channels, TrackInput track_input, const TrackMidiInput& track_midi_input = {});
	void list_inputs(TrackInput preferred);
	void list_midi_inputs(const TrackMidiInput& preferred);
	void confirm();
	TrackKind chosen_kind() const;
	juce::String default_name(TrackKind kind) const;
	bool is_default_name(const juce::String& text) const;
	void show_type();
	std::int64_t playhead_tick() const;
	TrackChannels chosen_channels() const;
	TrackInput chosen_input() const;
	TrackMidiInput chosen_midi_input() const;

	AppContext& context;
	TrackId editing;
	juce::TextEditor name;
	juce::ComboBox type;
	juce::ComboBox channels;
	juce::ComboBox input;
	juce::ComboBox midi_input;
	juce::TextButton cancel_button{"Cancel"};
	juce::TextButton confirm_button;
	std::vector<TrackInput> choices;
	std::vector<TrackMidiInput> midi_choices;
	std::array<Row, 4> rows;
};
