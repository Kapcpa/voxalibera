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

private:
	struct Row
	{
		juce::Label label;
		juce::Component* field = nullptr;
	};

	void show(const juce::String& track_name, TrackChannels track_channels, TrackInput track_input);
	void list_inputs(TrackInput preferred);
	void confirm();
	bool is_rack_chosen() const;
	void show_type();
	std::int64_t playhead_tick() const;
	TrackChannels chosen_channels() const;
	TrackInput chosen_input() const;

	AppContext& context;
	TrackId editing;
	juce::TextEditor name;
	juce::ComboBox type;
	juce::ComboBox channels;
	juce::ComboBox input;
	juce::TextButton cancel_button{"Cancel"};
	juce::TextButton confirm_button;
	std::vector<TrackInput> choices;
	std::array<Row, 4> rows;
};
