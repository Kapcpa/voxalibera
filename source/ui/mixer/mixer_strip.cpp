#include "ui/mixer/mixer_strip.h"

#include "core/project/automation.h"
#include "engine/levels.h"
#include "ui/theme.h"

#include <cmath>

namespace
{
	constexpr int PADDING = 6;
	constexpr int COLOUR_BAR_HEIGHT = 3;
	constexpr int PAN_SIZE = 34;
	constexpr int VALUE_HEIGHT = 16;
	constexpr int BUTTON_HEIGHT = 20;
	constexpr int BUTTON_GAP = 4;
	constexpr int NAME_PLATE_HEIGHT = 22;
	constexpr int FADER_WIDTH = 26;
	constexpr int METER_WIDTH = 9;
	constexpr int FADER_METER_GAP = 5;
	constexpr int GAP = 4;
	constexpr int SOUNDS_BUTTON_SIZE = 16;
	constexpr float NAME_FONT_SIZE = 12.0f;
	constexpr float VALUE_FONT_SIZE = 11.0f;
	constexpr float NAME_PLATE_ALPHA = 0.55f;
	constexpr double MIN_VOLUME_DB = -60.0;
	constexpr double MAX_VOLUME_DB = 6.0;
	constexpr double VOLUME_STEP_DB = 0.1;
	constexpr double VOLUME_SKEW_CENTRE_DB = -12.0;
	constexpr double PAN_STEP = 0.01;
	constexpr int PAN_PERCENT = 100;
	constexpr int OUTPUT_BAR_HEIGHT = 3;
	constexpr float AUTOMATION_DOT_SIZE = 5.0f;
	constexpr float AUTOMATION_DOT_MARGIN = 5.0f;

	juce::String describe_pan(double pan)
	{
		const auto percent = (int) std::lround(pan * PAN_PERCENT);

		if (percent == 0)
			return "C";

		return (percent < 0 ? "L" : "R") + juce::String(std::abs(percent));
	}

	juce::String describe_volume(float volume_db)
	{
		return volume_db <= SILENT_DB ? juce::String("-inf") : juce::String(volume_db, 1);
	}

	void style_value(juce::Label& label)
	{
		label.setFont(juce::FontOptions(VALUE_FONT_SIZE));
		label.setJustificationType(juce::Justification::centred);
		label.setColour(juce::Label::textColourId, theme::DIM_TEXT.brighter(0.5f));
	}
}

MixerStrip::MixerStrip(AppContext& context, TrackId id) : context(context), id(id)
{
	name.setFont(juce::FontOptions(NAME_FONT_SIZE, juce::Font::bold));
	name.setJustificationType(juce::Justification::centred);
	name.setEditable(false, true, false);
	name.setInterceptsMouseClicks(false, false);
	name.onTextChange = [this] { this->context.tracks.rename(this->id, name.getText()); };

	pan.setRange(-1.0, 1.0, PAN_STEP);
	pan.setDoubleClickReturnValue(true, 0.0);
	pan.setScrollWheelEnabled(false);
	pan.onValueChange = [this] {
		pan_value.setText(describe_pan(pan.getValue()), juce::dontSendNotification);
		this->context.tracks.set_pan(this->id, (float) pan.getValue());
	};
	style_value(pan_value);
	pan_value.setInterceptsMouseClicks(false, false);

	fader.setRange(MIN_VOLUME_DB, MAX_VOLUME_DB, VOLUME_STEP_DB);
	fader.setSkewFactorFromMidPoint(VOLUME_SKEW_CENTRE_DB);
	fader.setDoubleClickReturnValue(true, 0.0);
	fader.setScrollWheelEnabled(false);
	fader.onValueChange = [this] {
		show_volume((float) fader.getValue());
		set_volume((float) fader.getValue());
	};

	style_value(volume_value);
	volume_value.setEditable(false, true, false);
	volume_value.onTextChange = [this] { set_volume((float) volume_value.getText().getDoubleValue()); };

	style_toggle(mute_button, theme::MUTE);
	style_toggle(solo_button, theme::SOLO);
	mute_button.onClick = [this] { this->context.tracks.toggle(this->id, &Track::mute, "Mute Track"); };
	solo_button.onClick = [this] { this->context.tracks.toggle(this->id, &Track::solo, "Solo Track"); };
	meter_view.setInterceptsMouseClicks(false, false);
	plugins_button.onClick = [this] {
		if (on_show_plugins)
			on_show_plugins(this->id);
	};

	sounds_button.onClick = [this] { this->context.tracks.toggle(this->id, &Track::shows_sounds, "Show Sounds"); };
	addChildComponent(sounds_button);

	for (auto* child : std::initializer_list<juce::Component*>{&name, &volume_value, &fader, &meter_view, &plugins_button})
		addAndMakeVisible(child);

	if (!is_master())
		for (auto* child : std::initializer_list<juce::Component*>{&pan, &pan_value, &mute_button, &solo_button})
			addAndMakeVisible(child);
}

void MixerStrip::style_toggle(juce::TextButton& button, juce::Colour on_colour)
{
	button.setColour(juce::TextButton::buttonOnColourId, on_colour);
	button.setColour(juce::TextButton::textColourOnId, theme::WINDOW_BACKGROUND);
	button.setWantsKeyboardFocus(false);
}

void MixerStrip::set_volume(float volume_db)
{
	if (is_master())
		context.set_master_volume(volume_db);
	else
		context.tracks.set_volume(id, volume_db);
}

void MixerStrip::show_volume(float volume_db)
{
	if (!volume_value.isBeingEdited())
		volume_value.setText(describe_volume(volume_db), juce::dontSendNotification);
}

void MixerStrip::show_track(const Track& track, std::optional<juce::Colour> bus_colour, bool is_selected, LevelMeter* meter)
{
	colour = juce::Colour(track.colour);
	selected = is_selected;

	if (!name.isBeingEdited())
		name.setText(track.name, juce::dontSendNotification);

	output_colour = bus_colour;
	sounds_button.setVisible(!track.sounds.empty());
	sounds_button.show(track.shows_sounds);
	mute_button.setToggleState(track.mute, juce::dontSendNotification);
	solo_button.setToggleState(track.solo, juce::dontSendNotification);
	plugins_button.show(track);
	automated = !automated_parameters(track).empty();

	if (!pan.isMouseButtonDown())
		pan.setValue(track.pan, juce::dontSendNotification);

	if (!fader.isMouseButtonDown())
		fader.setValue(track.volume_db, juce::dontSendNotification);

	pan_value.setText(describe_pan(track.pan), juce::dontSendNotification);
	show_volume(track.volume_db);
	meter_view.show(meter);
	repaint();
}

void MixerStrip::show_master(const Track& master, float volume_db, bool is_selected, LevelMeter* meter)
{
	colour = theme::DIM_TEXT;
	selected = is_selected;
	name.setText(master.name, juce::dontSendNotification);
	plugins_button.show(master);
	automated = !automated_parameters(master).empty();

	if (!fader.isMouseButtonDown())
		fader.setValue(volume_db, juce::dontSendNotification);

	show_volume(volume_db);
	meter_view.show(meter);
	repaint();
}

void MixerStrip::update()
{
	meter_view.update();
	follow_automation();
}

void MixerStrip::follow_automation()
{
	const auto* track = context.project.find_track(id);
	const auto volume_automated = track != nullptr && !track->volume_automation.is_empty();
	const auto pan_automated = track != nullptr && !track->pan_automation.is_empty();
	fader.setEnabled(!volume_automated);
	volume_value.setEnabled(!volume_automated);
	pan.setEnabled(!pan_automated);

	if (volume_automated) {
		const auto volume_db = value_at_position(ParameterAddress::Kind::volume, context.position_now(ParameterAddress::volume_of(id)));
		fader.setValue(volume_db, juce::dontSendNotification);
		show_volume(volume_db);
	}

	if (pan_automated)
		show_pan(value_at_position(ParameterAddress::Kind::pan, context.position_now(ParameterAddress::pan_of(id))));
}

void MixerStrip::show_pan(float position)
{
	pan.setValue(position, juce::dontSendNotification);
	pan_value.setText(describe_pan(position), juce::dontSendNotification);
}

void MixerStrip::paint(juce::Graphics& graphics)
{
	graphics.fillAll(selected ? theme::WIDGET_BACKGROUND : theme::PANEL_BACKGROUND);

	graphics.setColour(colour);
	graphics.fillRect(getLocalBounds().removeFromTop(COLOUR_BAR_HEIGHT));

	graphics.setColour(colour.withAlpha(NAME_PLATE_ALPHA));
	graphics.fillRect(name_plate);

	if (output_colour) {
		graphics.setColour(*output_colour);
		graphics.fillRect(name_plate.withHeight(OUTPUT_BAR_HEIGHT));
	}

	if (automated) {
		graphics.setColour(theme::ACCENT);
		graphics.fillEllipse((float) getWidth() - AUTOMATION_DOT_MARGIN - AUTOMATION_DOT_SIZE, (float) COLOUR_BAR_HEIGHT + AUTOMATION_DOT_MARGIN, AUTOMATION_DOT_SIZE, AUTOMATION_DOT_SIZE);
	}

	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawVerticalLine(getWidth() - 1, 0.0f, (float) getHeight());
}

void MixerStrip::resized()
{
	auto area = getLocalBounds().withTrimmedTop(COLOUR_BAR_HEIGHT);

	name_plate = area.removeFromBottom(NAME_PLATE_HEIGHT);
	name.setBounds(name_plate);
	area.reduce(PADDING, PADDING);

	auto buttons = area.removeFromBottom(BUTTON_HEIGHT);
	const auto button_width = (buttons.getWidth() - BUTTON_GAP) / 2;
	mute_button.setBounds(buttons.removeFromLeft(button_width));
	solo_button.setBounds(buttons.removeFromRight(button_width));
	area.removeFromBottom(BUTTON_GAP);
	plugins_button.setBounds(area.removeFromBottom(BUTTON_HEIGHT));
	area.removeFromBottom(GAP);

	sounds_button.setBounds(area.withSize(SOUNDS_BUTTON_SIZE, SOUNDS_BUTTON_SIZE));
	pan.setBounds(area.removeFromTop(PAN_SIZE).withSizeKeepingCentre(PAN_SIZE, PAN_SIZE));
	pan_value.setBounds(area.removeFromTop(VALUE_HEIGHT));
	area.removeFromTop(GAP);
	volume_value.setBounds(area.removeFromTop(VALUE_HEIGHT));

	auto fader_and_meter = area.withSizeKeepingCentre(FADER_WIDTH + FADER_METER_GAP + METER_WIDTH, area.getHeight());
	fader.setBounds(fader_and_meter.removeFromLeft(FADER_WIDTH));
	fader_and_meter.removeFromLeft(FADER_METER_GAP);
	meter_view.setBounds(fader_and_meter.removeFromLeft(METER_WIDTH).reduced(0, ThemeLookAndFeel::SLIDER_END_MARGIN));
}

void MixerStrip::show_menu()
{
	juce::PopupMenu menu;
	menu.addItem("Show automation", !is_sound(), false, [strip = juce::Component::SafePointer<MixerStrip>(this)] {
		if (strip != nullptr && strip->on_show_automation)
			strip->on_show_automation(strip->id);
	});
	menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
}

void MixerStrip::mouseDown(const juce::MouseEvent& event)
{
	if (event.mods.isPopupMenu()) {
		context.selection.select_only(id);
		show_menu();
		return;
	}

	if (is_master()) {
		context.selection.select_master();
		return;
	}

	if (event.getNumberOfClicks() == 2 && name_plate.contains(event.getPosition())) {
		name.showEditor();
		return;
	}

	if (event.mods.isShiftDown())
		context.selection.toggle(id);
	else
		context.selection.select_only(id);
}
