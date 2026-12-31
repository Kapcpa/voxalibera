#include "ui/drum_rack/sound_controls.h"

#include "ui/theme.h"

namespace
{
	constexpr int PADDING = 10;
	constexpr int TITLE_HEIGHT = 22;
	constexpr int KNOB_HEIGHT = 106;
	constexpr int CHOKE_HEIGHT = 24;
	constexpr int CHOKE_LABEL_WIDTH = 64;
	constexpr int CHOKE_WIDTH = 90;
	constexpr int GAP = 8;
	constexpr float TITLE_FONT_SIZE = 14.0f;
	constexpr float LABEL_FONT_SIZE = 12.0f;
	constexpr double PERCENT = 100.0;
	constexpr double PERCENT_STEP = 1.0;
	constexpr double TUNE_STEP = 0.1;
	constexpr int KNOBS = 2;
	constexpr int HINT_HEIGHT = 34;
	constexpr auto CHOKE_HINT = "Sounds in the same group cut each other off.";
	constexpr int NO_CHOKE_ID = 1;
}

SoundControls::SoundControls(AppContext& context) : context(context)
{
	title.setFont(juce::FontOptions(TITLE_FONT_SIZE, juce::Font::bold));
	addAndMakeVisible(title);

	tune.set_range(-DrumRackEditor::MAX_TUNE, DrumRackEditor::MAX_TUNE, TUNE_STEP, 0.0);
	decay.set_range(0.0, PERCENT, PERCENT_STEP, PERCENT);
	tune.slider.setTextValueSuffix(" st");
	decay.slider.setTextValueSuffix(" %");
	tune.slider.onValueChange = [this] { this->context.drums.set_tune(shown, (float) tune.slider.getValue()); };
	decay.slider.onValueChange = [this] { this->context.drums.set_decay(shown, (float) (decay.slider.getValue() / PERCENT)); };

	choke_name.setText("Choke", juce::dontSendNotification);
	choke_name.setFont(juce::FontOptions(LABEL_FONT_SIZE));
	choke.setWantsKeyboardFocus(false);
	choke.addItem("Off", NO_CHOKE_ID);

	for (int group = 1; group <= DrumRackEditor::CHOKE_GROUPS; ++group)
		choke.addItem("Group " + juce::String(group), NO_CHOKE_ID + group);

	choke.onChange = [this] { this->context.drums.set_choke_group(shown, choke.getSelectedId() - NO_CHOKE_ID); };
	addAndMakeVisible(tune);
	addAndMakeVisible(decay);
	addAndMakeVisible(choke_name);
	addAndMakeVisible(choke);

	choke_hint.setText(CHOKE_HINT, juce::dontSendNotification);
	choke_hint.setFont(juce::FontOptions(LABEL_FONT_SIZE));
	choke_hint.setColour(juce::Label::textColourId, theme::DIM_TEXT);
	choke_hint.setJustificationType(juce::Justification::topLeft);
	addAndMakeVisible(choke_hint);
}

void SoundControls::show(const Track* sound)
{
	setVisible(sound != nullptr);

	if (sound == nullptr)
		return;

	shown = sound->id;
	title.setText(sound->name, juce::dontSendNotification);
	tune.show(sound->sample.tune);
	decay.show(sound->sample.decay * PERCENT);
	choke.setSelectedId(NO_CHOKE_ID + sound->sample.choke_group, juce::dontSendNotification);
}

void SoundControls::paint(juce::Graphics& graphics)
{
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawVerticalLine(0, 0.0f, (float) getHeight());
}

void SoundControls::resized()
{
	auto area = getLocalBounds().reduced(PADDING);
	title.setBounds(area.removeFromTop(TITLE_HEIGHT));

	auto knobs = area.removeFromTop(KNOB_HEIGHT);
	const auto width = knobs.getWidth() / KNOBS;

	for (auto* knob : {&tune, &decay})
		knob->setBounds(knobs.removeFromLeft(width));

	area.removeFromTop(GAP);
	auto choke_row = area.removeFromTop(CHOKE_HEIGHT);
	choke_name.setBounds(choke_row.removeFromLeft(CHOKE_LABEL_WIDTH));
	choke.setBounds(choke_row.removeFromLeft(CHOKE_WIDTH));
	area.removeFromTop(GAP);
	choke_hint.setBounds(area.removeFromTop(HINT_HEIGHT));
}
