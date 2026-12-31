#include "ui/tracks/track_header.h"

#include "core/automation/parameter_automation.h"
#include "core/project/takes.h"
#include "ui/theme.h"
#include "ui/timeline/timeline_layout.h"
#include "ui/widgets/chevron.h"

#include <cmath>

namespace
{
	constexpr int COLOUR_STRIP_WIDTH = 6;
	constexpr int PADDING = 8;
	constexpr int ROW_HEIGHT = 22;
	constexpr int TOGGLE_SIZE = 22;
	constexpr int PLUGINS_BUTTON_WIDTH = 28;
	constexpr int TOGGLE_GAP = 3;
	constexpr int ACTIVITY_WIDTH = 12;
	constexpr int DETAILS_WIDTH = 82;
	constexpr int EXPANDER_HEIGHT = 11;
	constexpr int REORDER_THRESHOLD = 4;
	constexpr int KEEP_COMP_WIDTH = 78;
	constexpr int VOLUME_TEXT_WIDTH = 54;
	constexpr float NAME_FONT_SIZE = 14.0f;
	constexpr float DETAILS_FONT_SIZE = 12.0f;
	constexpr double MIN_VOLUME_DB = -60.0;
	constexpr double MAX_VOLUME_DB = 6.0;
	constexpr double VOLUME_STEP_DB = 0.1;
	constexpr double VOLUME_SKEW_CENTRE_DB = -12.0;
	constexpr auto DRUM_RACK_DETAILS = "Drum rack";
	constexpr auto NO_INSTRUMENT_DETAILS = "No instrument";
	constexpr auto BUS_DETAILS = "Bus";
	constexpr auto MASTER_DETAILS = "Main output";
}

TrackHeader::TrackHeader(AppContext& context, TrackId id) : context(context), id(id)
{
	name.setFont(juce::FontOptions(NAME_FONT_SIZE, juce::Font::bold));
	name.setEditable(false, true, false);
	name.setInterceptsMouseClicks(false, false);
	name.onTextChange = [this] { this->context.tracks.rename(this->id, name.getText()); };

	details.setFont(juce::FontOptions(DETAILS_FONT_SIZE));
	details.setColour(juce::Label::textColourId, theme::DIM_TEXT);
	details.setInterceptsMouseClicks(false, false);

	style_toggle(arm_button, theme::RECORD);
	style_toggle(mute_button, theme::MUTE);
	style_toggle(solo_button, theme::SOLO);
	keep_comp_button.setWantsKeyboardFocus(false);
	keep_comp_button.setTooltip("Keep what plays now and remove the other takes");
	keep_comp_button.onClick = [this] { this->context.clips.keep_comp(this->id); };
	takes_count.setFont(juce::FontOptions(DETAILS_FONT_SIZE));
	takes_count.setColour(juce::Label::textColourId, theme::DIM_TEXT);
	takes_count.setInterceptsMouseClicks(false, false);
	arm_button.onClick = [this] { this->context.tracks.toggle(this->id, &Track::armed, "Arm Track"); };
	mute_button.onClick = [this] { this->context.tracks.toggle(this->id, &Track::mute, "Mute Track"); };
	solo_button.onClick = [this] { this->context.tracks.toggle(this->id, &Track::solo, "Solo Track"); };
	plugins_button.onClick = [this] {
		if (on_show_plugins)
			on_show_plugins(this->id);
	};

	volume.setRange(MIN_VOLUME_DB, MAX_VOLUME_DB, VOLUME_STEP_DB);
	volume.setSkewFactorFromMidPoint(VOLUME_SKEW_CENTRE_DB);
	volume.setDoubleClickReturnValue(true, 0.0);
	volume.setScrollWheelEnabled(false);
	volume.setTextValueSuffix(" dB");
	volume.setNumDecimalPlacesToDisplay(1);
	volume.setTextBoxStyle(juce::Slider::TextBoxRight, false, VOLUME_TEXT_WIDTH, ROW_HEIGHT);
	volume.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
	volume.onValueChange = [this] { set_volume((float) volume.getValue()); };

	for (auto* child : std::initializer_list<juce::Component*>{&name, &details, &midi_activity, &plugins_button, &arm_button, &mute_button, &solo_button, &volume, &takes_count, &keep_comp_button})
		addAndMakeVisible(child);

	arm_button.setVisible(context.project.has_input(id));
	midi_activity.setVisible(context.project.is_instrument_track(id));
	mute_button.setVisible(!is_master());
	solo_button.setVisible(!is_master());
}

juce::String TrackHeader::describe_details(const Track& track) const
{
	if (is_master())
		return MASTER_DETAILS;

	if (track.kind == TrackKind::drum_rack)
		return DRUM_RACK_DETAILS;

	if (track.kind == TrackKind::instrument)
		return track.instrument ? track.instrument->name : juce::String(NO_INSTRUMENT_DETAILS);

	return is_track() ? describe_channels(track.channels) + " · " + describe_input(track.input, track.channels) : juce::String(BUS_DETAILS);
}

bool TrackHeader::is_track() const
{
	return !is_master() && !context.project.is_bus(id);
}

void TrackHeader::set_volume(float volume_db)
{
	if (is_master())
		context.set_master_volume(volume_db);
	else
		context.tracks.set_volume(id, volume_db);
}

void TrackHeader::style_toggle(juce::TextButton& button, juce::Colour on_colour)
{
	button.setColour(juce::TextButton::buttonOnColourId, on_colour);
	button.setColour(juce::TextButton::textColourOnId, theme::WINDOW_BACKGROUND);
	button.setWantsKeyboardFocus(false);
}

void TrackHeader::show(const Track& track, bool is_selected)
{
	colour = juce::Colour(track.colour);
	selected = is_selected;

	if (!name.isBeingEdited())
		name.setText(track.name, juce::dontSendNotification);

	details.setText(describe_details(track), juce::dontSendNotification);
	automated = !automated_parameters(track).empty();
	expanded = track.expanded;
	takes_count.setText(juce::String(lane_count(track)) + " takes", juce::dontSendNotification);
	takes_count.setVisible(shows_lanes(track));
	keep_comp_button.setVisible(shows_lanes(track));

	arm_button.setToggleState(track.armed, juce::dontSendNotification);
	mute_button.setToggleState(track.mute, juce::dontSendNotification);
	solo_button.setToggleState(track.solo, juce::dontSendNotification);
	plugins_button.show(track);

	if (!volume.isMouseButtonDown())
		volume.setValue(is_master() ? context.project.master_volume_db : track.volume_db, juce::dontSendNotification);

	repaint();
}

void TrackHeader::follow_automation()
{
	const auto* track = context.project.find_track(id);
	const auto volume_automated = track != nullptr && !track->volume_automation.is_empty();
	volume.setEnabled(!volume_automated);

	if (volume_automated)
		volume.setValue(value_at_position(ParameterAddress::Kind::volume, context.position_now(ParameterAddress::volume_of(id))), juce::dontSendNotification);
}

void TrackHeader::show_midi_activity()
{
	if (!midi_activity.isVisible())
		return;

	const auto* track = context.project.find_track(id);
	midi_activity.show(track != nullptr && track->armed && context.midi.is_active(track->midi_input));
}

void TrackHeader::paint(juce::Graphics& graphics)
{
	graphics.fillAll(selected ? theme::WIDGET_BACKGROUND : theme::PANEL_BACKGROUND);
	graphics.setColour(colour);
	graphics.fillRect(getLocalBounds().removeFromLeft(COLOUR_STRIP_WIDTH));
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawHorizontalLine(getHeight() - 1, 0.0f, (float) getWidth());
	paint_expander(graphics, expander_area().toFloat().getCentre(), expanded, expander_hovered ? theme::TEXT : automated ? theme::ACCENT
																														 : theme::DIM_TEXT);
}

juce::Rectangle<int> TrackHeader::expander_area() const
{
	return getLocalBounds().withTrimmedLeft(COLOUR_STRIP_WIDTH).removeFromBottom(EXPANDER_HEIGHT);
}

void TrackHeader::resized()
{
	auto area = getLocalBounds().withTrimmedLeft(COLOUR_STRIP_WIDTH).reduced(PADDING, PADDING / 2);

	auto top = area.removeFromTop(ROW_HEIGHT);

	for (auto* button : {&solo_button, &mute_button, &arm_button}) {
		if (!button->isVisible())
			continue;

		button->setBounds(top.removeFromRight(TOGGLE_SIZE));
		top.removeFromRight(TOGGLE_GAP);
	}

	plugins_button.setBounds(top.removeFromRight(PLUGINS_BUTTON_WIDTH));
	top.removeFromRight(TOGGLE_GAP);

	if (midi_activity.isVisible())
		midi_activity.setBounds(top.removeFromRight(ACTIVITY_WIDTH));

	name.setBounds(top);
	area.removeFromTop(TOGGLE_GAP);

	auto bottom = area.removeFromTop(ROW_HEIGHT);
	details.setBounds(bottom.removeFromLeft(DETAILS_WIDTH));
	volume.setBounds(bottom);

	auto takes_row = getLocalBounds().withTrimmedLeft(COLOUR_STRIP_WIDTH).withTrimmedTop(TimelineViewport::TRACK_HEIGHT).reduced(PADDING, PADDING / 2).removeFromTop(ROW_HEIGHT);
	keep_comp_button.setBounds(takes_row.removeFromRight(KEEP_COMP_WIDTH));
	takes_row.removeFromRight(TOGGLE_GAP);
	takes_count.setBounds(takes_row);
}

void TrackHeader::mouseMove(const juce::MouseEvent& event)
{
	const auto hovered = expander_area().contains(event.getPosition());

	if (hovered == expander_hovered)
		return;

	expander_hovered = hovered;
	setMouseCursor(hovered ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
	repaint();
}

void TrackHeader::mouseExit(const juce::MouseEvent&)
{
	expander_hovered = false;
	setMouseCursor(juce::MouseCursor::NormalCursor);
	repaint();
}

void TrackHeader::mouseDown(const juce::MouseEvent& event)
{
	reorder_allowed = false;
	reordering = false;

	if (expander_area().contains(event.getPosition())) {
		context.tracks.toggle(id, &Track::expanded, expanded ? "Collapse Track" : "Expand Track");
		return;
	}

	if (event.x < COLOUR_STRIP_WIDTH + PADDING && !is_master()) {
		choose_colour();
		return;
	}

	if (event.mods.isShiftDown())
		context.selection.toggle(id);
	else
		context.selection.select_only(id);

	if (event.getNumberOfClicks() != 2) {
		reorder_allowed = is_track() && !event.mods.isShiftDown();
		return;
	}

	if (is_master())
		return;

	if (name.getBounds().contains(event.getPosition()))
		name.showEditor();
	else if (details.getBounds().contains(event.getPosition()) && is_track() && on_edit)
		on_edit(id);
}

void TrackHeader::mouseDrag(const juce::MouseEvent& event)
{
	if (!reorder_allowed || (!reordering && std::abs(event.getDistanceFromDragStartY()) < REORDER_THRESHOLD))
		return;

	reordering = true;
	setMouseCursor(juce::MouseCursor::DraggingHandCursor);

	if (on_reorder_drag)
		on_reorder_drag(event.getEventRelativeTo(getParentComponent()).y);
}

void TrackHeader::mouseUp(const juce::MouseEvent& event)
{
	if (!reordering)
		return;

	reordering = false;
	setMouseCursor(juce::MouseCursor::NormalCursor);

	if (on_reorder_drop)
		on_reorder_drop(id, event.getEventRelativeTo(getParentComponent()).y);
}

void TrackHeader::choose_colour()
{
	juce::PopupMenu menu;

	for (size_t position = 0; position < TRACK_COLOURS.size(); ++position)
		menu.addColouredItem((int) position + 1, TRACK_COLOURS[position].name, juce::Colour(TRACK_COLOURS[position].argb));

	menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [header = juce::Component::SafePointer<TrackHeader>(this)](int choice) {
		if (header != nullptr && choice > 0)
			header->context.tracks.set_colour(header->id, TRACK_COLOURS[(size_t) choice - 1].argb);
	});
}
