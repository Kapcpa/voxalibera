#include "ui/drum_rack/sound_controls.h"

#include "core/project/automation.h"
#include "ui/theme.h"

namespace
{
	constexpr int PADDING = 10;
	constexpr int TITLE_HEIGHT = 22;
	constexpr int LABEL_HEIGHT = 18;
	constexpr int VALUE_HEIGHT = 18;
	constexpr int KNOB_HEIGHT = 88;
	constexpr int CHOKE_HEIGHT = 24;
	constexpr int CHOKE_LABEL_WIDTH = 64;
	constexpr int CHOKE_WIDTH = 90;
	constexpr int GAP = 8;
	constexpr float TITLE_FONT_SIZE = 14.0f;
	constexpr float LABEL_FONT_SIZE = 12.0f;
	constexpr double PERCENT = 100.0;
	constexpr double PERCENT_STEP = 1.0;
	constexpr double TUNE_STEP = 0.1;
	constexpr int NO_CHOKE_ID = 1;
}

SoundControls::SoundControls(AppContext& context) : context(context)
{
	title.setFont(juce::FontOptions(TITLE_FONT_SIZE, juce::Font::bold));
	addAndMakeVisible(title);

	set_up(pan, "Pan", -PERCENT, PERCENT, PERCENT_STEP, 0.0);
	set_up(tune, "Tune", -DrumRackEditor::MAX_TUNE, DrumRackEditor::MAX_TUNE, TUNE_STEP, 0.0);
	set_up(decay, "Decay", 0.0, PERCENT, PERCENT_STEP, PERCENT);
	tune.slider.setTextValueSuffix(" st");
	decay.slider.setTextValueSuffix(" %");
	pan.slider.onValueChange = [this] { this->context.tracks.set_pan(shown, (float) (pan.slider.getValue() / PERCENT)); };
	tune.slider.onValueChange = [this] { this->context.drums.set_tune(shown, (float) tune.slider.getValue()); };
	decay.slider.onValueChange = [this] { this->context.drums.set_decay(shown, (float) (decay.slider.getValue() / PERCENT)); };

	choke_name.setText("Choke", juce::dontSendNotification);
	choke_name.setFont(juce::FontOptions(LABEL_FONT_SIZE));
	choke.setTooltip("Sounds in the same group cut each other, like an open and a closed hat");
	choke.setWantsKeyboardFocus(false);
	choke.addItem("Off", NO_CHOKE_ID);

	for (int group = 1; group <= DrumRackEditor::CHOKE_GROUPS; ++group)
		choke.addItem("Group " + juce::String(group), NO_CHOKE_ID + group);

	choke.onChange = [this] { this->context.drums.set_choke_group(shown, choke.getSelectedId() - NO_CHOKE_ID); };
	addAndMakeVisible(choke_name);
	addAndMakeVisible(choke);
}

void SoundControls::set_up(Knob& knob, const juce::String& text, double lowest, double highest, double step, double default_value)
{
	knob.slider.setRange(lowest, highest, step);
	knob.slider.setDoubleClickReturnValue(true, default_value);
	knob.slider.setScrollWheelEnabled(false);
	knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, (WIDTH - 2 * PADDING) / 3, VALUE_HEIGHT);
	knob.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
	knob.name.setText(text, juce::dontSendNotification);
	knob.name.setFont(juce::FontOptions(LABEL_FONT_SIZE));
	knob.name.setJustificationType(juce::Justification::centred);
	addAndMakeVisible(knob.slider);
	addAndMakeVisible(knob.name);
}

void SoundControls::show(const Track* sound)
{
	setVisible(sound != nullptr);

	if (sound == nullptr)
		return;

	const auto show_value = [](Knob& knob, double value) {
		if (!knob.slider.isMouseButtonDown())
			knob.slider.setValue(value, juce::dontSendNotification);
	};

	shown = sound->id;
	title.setText(sound->name, juce::dontSendNotification);
	show_value(pan, sound->pan * PERCENT);
	show_value(tune, sound->sample.tune);
	show_value(decay, sound->sample.decay * PERCENT);
	choke.setSelectedId(NO_CHOKE_ID + sound->sample.choke_group, juce::dontSendNotification);
}

void SoundControls::follow_automation()
{
	const auto* sound = context.project.find_track(shown);
	const auto automated = sound != nullptr && !sound->pan_automation.is_empty();
	pan.slider.setEnabled(!automated);

	if (automated)
		pan.slider.setValue(value_at_position(ParameterAddress::Kind::pan, context.position_now(ParameterAddress::pan_of(shown))) * PERCENT, juce::dontSendNotification);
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

	auto names = area.removeFromTop(LABEL_HEIGHT);
	auto knobs = area.removeFromTop(KNOB_HEIGHT);
	const auto width = knobs.getWidth() / 3;

	for (auto* knob : {&pan, &tune, &decay}) {
		knob->name.setBounds(names.removeFromLeft(width));
		knob->slider.setBounds(knobs.removeFromLeft(width));
	}

	area.removeFromTop(GAP);
	auto choke_row = area.removeFromTop(CHOKE_HEIGHT);
	choke_name.setBounds(choke_row.removeFromLeft(CHOKE_LABEL_WIDTH));
	choke.setBounds(choke_row.removeFromLeft(CHOKE_WIDTH));
}
