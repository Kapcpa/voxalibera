#include "ui/drum_rack/sound_row.h"

#include "core/media/project_folders.h"
#include "ui/theme.h"

namespace
{
	constexpr int COLOUR_STRIP_WIDTH = 4;
	constexpr int TOGGLE_SIZE = 22;
	constexpr int GAP = 3;
	constexpr int FILE_MARGIN = 12;
	constexpr float NAME_FONT_SIZE = 13.0f;
	constexpr float FILE_FONT_SIZE = 12.0f;
}

SoundRow::SoundRow(AppContext& context, TrackId id) : context(context), id(id)
{
	name.setFont(juce::FontOptions(NAME_FONT_SIZE, juce::Font::bold));
	name.setInterceptsMouseClicks(false, false);
	name.onTextChange = [this] { this->context.tracks.rename(this->id, name.getText()); };
	style_toggle(mute_button, theme::MUTE);
	style_toggle(solo_button, theme::SOLO);
	mute_button.onClick = [this] { this->context.tracks.toggle(this->id, &Track::mute, "Mute Sound"); };
	solo_button.onClick = [this] { this->context.tracks.toggle(this->id, &Track::solo, "Solo Sound"); };

	for (auto* child : std::initializer_list<juce::Component*>{&name, &mute_button, &solo_button})
		addAndMakeVisible(child);
}

void SoundRow::style_toggle(juce::TextButton& button, juce::Colour on_colour)
{
	button.setColour(juce::TextButton::buttonOnColourId, on_colour);
	button.setColour(juce::TextButton::textColourOnId, theme::WINDOW_BACKGROUND);
	button.setWantsKeyboardFocus(false);
}

void SoundRow::show(const Track& sound, bool is_selected)
{
	colour = juce::Colour(sound.colour);
	selected = is_selected;
	file_name = media_display_name(sound.sample.file);
	mute_button.setToggleState(sound.mute, juce::dontSendNotification);
	solo_button.setToggleState(sound.solo, juce::dontSendNotification);

	if (!name.isBeingEdited())
		name.setText(sound.name, juce::dontSendNotification);

	repaint();
}

void SoundRow::show_drop_target(bool is_target)
{
	if (drop_target == is_target)
		return;

	drop_target = is_target;
	repaint();
}

void SoundRow::paint(juce::Graphics& graphics)
{
	graphics.fillAll(selected ? theme::WIDGET_BACKGROUND : theme::PANEL_BACKGROUND);
	graphics.setColour(colour);
	graphics.fillRect(getLocalBounds().removeFromLeft(COLOUR_STRIP_WIDTH));

	graphics.setColour(theme::DIM_TEXT);
	graphics.setFont(juce::FontOptions(FILE_FONT_SIZE));
	graphics.drawText(file_name, getLocalBounds().withTrimmedLeft(NAME_WIDTH + FILE_MARGIN), juce::Justification::centredLeft);

	if (drop_target) {
		graphics.setColour(theme::DROP_TARGET);
		graphics.fillRect(getLocalBounds().removeFromLeft(NAME_WIDTH));
	}

	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawHorizontalLine(getHeight() - 1, 0.0f, (float) getWidth());
}

void SoundRow::resized()
{
	auto area = getLocalBounds().removeFromLeft(NAME_WIDTH).withTrimmedLeft(COLOUR_STRIP_WIDTH);

	for (auto* button : {&solo_button, &mute_button}) {
		button->setBounds(area.removeFromRight(TOGGLE_SIZE).withSizeKeepingCentre(TOGGLE_SIZE, TOGGLE_SIZE));
		area.removeFromRight(GAP);
	}

	name.setBounds(area);
}

void SoundRow::mouseDown(const juce::MouseEvent& event)
{
	if (event.mods.isPopupMenu()) {
		context.selection.select_only(id);
		show_menu();
		return;
	}

	context.selection.select_only(id);
	context.audition(id);
}

void SoundRow::show_menu()
{
	const auto with_row = [row = juce::Component::SafePointer<SoundRow>(this)](void (*action)(SoundRow&)) {
		return [row, action] {
			if (row != nullptr)
				action(*row);
		};
	};

	juce::PopupMenu menu;
	menu.addItem("Rename", with_row([](SoundRow& row) { row.name.showEditor(); }));
	menu.addItem("Replace Sample...", with_row([](SoundRow& row) {
					 if (row.on_replace)
						 row.on_replace(row.id);
				 }));
	menu.addSeparator();
	menu.addItem("Delete Sound", with_row([](SoundRow& row) {
					 row.context.selection.select_only(row.id);
					 row.context.tracks.remove_selected();
				 }));
	menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
}
