#include "ui/tracks/track_dialog.h"

#include "ui/settings/settings_widgets.h"
#include "ui/tracks/input_choices.h"

#include <algorithm>

namespace
{
	constexpr int WIDTH = 480;
	constexpr int HEIGHT = 236;
	constexpr int AUDIO_ID = 1;
	constexpr int DRUM_RACK_ID = 2;
	constexpr int MONO_ID = 1;
	constexpr int STEREO_ID = 2;
	constexpr auto CREATE_TEXT = "Create";
	constexpr auto APPLY_TEXT = "Apply";
}

TrackDialog::TrackDialog(AppContext& context) : context(context)
{
	rows[0].label.setText("Name", juce::dontSendNotification);
	rows[0].field = &name;
	rows[1].label.setText("Type", juce::dontSendNotification);
	rows[1].field = &type;
	rows[2].label.setText("Channels", juce::dontSendNotification);
	rows[2].field = &channels;
	rows[3].label.setText("Input", juce::dontSendNotification);
	rows[3].field = &input;

	type.addItem("Audio", AUDIO_ID);
	type.addItem("Drum Rack", DRUM_RACK_ID);
	type.onChange = [this] { show_type(); };

	channels.addItem("Mono", MONO_ID);
	channels.addItem("Stereo", STEREO_ID);
	channels.onChange = [this] { list_inputs(aligned_input(chosen_input(), chosen_channels())); };

	name.onReturnKey = [this] { confirm(); };
	name.onEscapeKey = [this] { on_finished(); };
	cancel_button.onClick = [this] { on_finished(); };
	confirm_button.onClick = [this] { confirm(); };

	for (auto& row : rows) {
		addAndMakeVisible(row.label);
		addAndMakeVisible(row.field);
	}

	addAndMakeVisible(cancel_button);
	addAndMakeVisible(confirm_button);
	setSize(WIDTH, HEIGHT);
}

void TrackDialog::prepare_new()
{
	editing = {};
	confirm_button.setButtonText(CREATE_TEXT);
	type.setSelectedId(AUDIO_ID, juce::dontSendNotification);
	type.setEnabled(true);
	show(context.tracks.next_default_name(), TrackChannels::mono, TrackInput{});
	show_type();
}

void TrackDialog::prepare_edit(TrackId id)
{
	const auto* track = context.project.find_track(id);

	if (track == nullptr)
		return;

	editing = id;
	confirm_button.setButtonText(APPLY_TEXT);
	type.setSelectedId(AUDIO_ID, juce::dontSendNotification);
	type.setEnabled(false);
	show(track->name, track->channels, track->input);
	show_type();
}

bool TrackDialog::is_rack_chosen() const
{
	return type.getSelectedId() == DRUM_RACK_ID;
}

void TrackDialog::show_type()
{
	const auto audio_name = context.tracks.next_default_name();
	const auto rack_name = context.drums.next_default_name();
	channels.setEnabled(!is_rack_chosen());
	input.setEnabled(!is_rack_chosen());

	if (!editing.is_valid() && name.getText() == (is_rack_chosen() ? audio_name : rack_name))
		name.setText(is_rack_chosen() ? rack_name : audio_name, juce::dontSendNotification);
}

std::int64_t TrackDialog::playhead_tick() const
{
	const auto rate = context.engine.sample_rate.load();
	return rate > 0.0 ? samples_to_ticks(context.engine.transport.position(), context.project.tempo, rate) : 0;
}

void TrackDialog::show(const juce::String& track_name, TrackChannels track_channels, TrackInput track_input)
{
	name.setText(track_name, juce::dontSendNotification);
	name.selectAll();
	channels.setSelectedId(track_channels == TrackChannels::stereo ? STEREO_ID : MONO_ID, juce::dontSendNotification);
	list_inputs(track_input);
	name.grabKeyboardFocus();
}

TrackChannels TrackDialog::chosen_channels() const
{
	return channels.getSelectedId() == STEREO_ID ? TrackChannels::stereo : TrackChannels::mono;
}

TrackInput TrackDialog::chosen_input() const
{
	const auto chosen = input.getSelectedItemIndex();
	return chosen < 0 || (size_t) chosen >= choices.size() ? TrackInput{} : choices[(size_t) chosen];
}

void TrackDialog::list_inputs(TrackInput preferred)
{
	const auto track_channels = chosen_channels();

	input.clear(juce::dontSendNotification);
	choices = input_choices(context.engine.device_manager, track_channels, preferred);

	for (size_t index = 0; index < choices.size(); ++index)
		input.addItem(describe_input(choices[index], track_channels), (int) index + 1);

	const auto selected = std::find(choices.begin(), choices.end(), preferred);
	input.setSelectedItemIndex(selected == choices.end() ? 0 : (int) (selected - choices.begin()), juce::dontSendNotification);
}

void TrackDialog::confirm()
{
	const TrackSettings settings{name.getText().trim(), chosen_channels(), chosen_input()};

	if (editing.is_valid()) {
		context.tracks.change_settings(editing, settings);
	} else if (is_rack_chosen()) {
		context.drums.add_rack(settings.name, playhead_tick());
		on_rack_added();
	} else {
		context.tracks.add(settings);
	}

	on_finished();
}

void TrackDialog::resized()
{
	using namespace settings_layout;
	auto area = getLocalBounds().reduced(PAGE_PADDING);

	for (auto& row : rows) {
		auto line = area.removeFromTop(ROW_HEIGHT);
		row.label.setBounds(line.removeFromLeft(LABEL_WIDTH));
		row.field->setBounds(line);
		area.removeFromTop(ROW_GAP);
	}

	auto buttons = area.removeFromBottom(ROW_HEIGHT);
	confirm_button.setBounds(buttons.removeFromRight(BUTTON_WIDTH));
	buttons.removeFromRight(ROW_GAP);
	cancel_button.setBounds(buttons.removeFromRight(BUTTON_WIDTH));
}
