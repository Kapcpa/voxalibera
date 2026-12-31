#include "ui/drum_rack/step_controls.h"

#include "core/automation/automatable_parameters.h"
#include "ui/theme.h"

#include <algorithm>

namespace
{
	constexpr int PADDING = 10;
	constexpr int TITLE_HEIGHT = 22;
	constexpr int KNOB_HEIGHT = 106;
	constexpr int HINT_HEIGHT = 34;
	constexpr int GAP = 8;
	constexpr int KNOBS = 3;
	constexpr float TITLE_FONT_SIZE = 14.0f;
	constexpr float HINT_FONT_SIZE = 12.0f;
	constexpr double PERCENT = 100.0;
	constexpr double PAN_STEP = 0.01;
	constexpr double TUNE_STEP = 0.1;
	constexpr double DECAY_STEP = 1.0;
	constexpr auto HINT = "Added to the settings of the sound.";
}

StepControls::StepControls(AppContext& context) : context(context)
{
	title.setFont(juce::FontOptions(TITLE_FONT_SIZE, juce::Font::bold));
	hint.setText(HINT, juce::dontSendNotification);
	hint.setFont(juce::FontOptions(HINT_FONT_SIZE));
	hint.setColour(juce::Label::textColourId, theme::DIM_TEXT);
	hint.setJustificationType(juce::Justification::topLeft);

	pan.set_range(-1.0, 1.0, PAN_STEP, 0.0);
	tune.set_range(-DrumRackEditor::MAX_TUNE, DrumRackEditor::MAX_TUNE, TUNE_STEP, 0.0);
	decay.set_range(-PERCENT, PERCENT, DECAY_STEP, 0.0);
	pan.slider.textFromValueFunction = [](double value) { return describe_pan((float) value); };
	pan.slider.updateText();
	tune.slider.setTextValueSuffix(" st");
	decay.slider.setTextValueSuffix(" %");
	pan.slider.onValueChange = [this] { this->context.steps.set_selected("Step Pan", &Note::pan, (float) pan.slider.getValue()); };
	tune.slider.onValueChange = [this] { this->context.steps.set_selected("Step Tune", &Note::tune, (float) tune.slider.getValue()); };
	decay.slider.onValueChange = [this] { this->context.steps.set_selected("Step Decay", &Note::decay, (float) (decay.slider.getValue() / PERCENT)); };

	for (auto* child : std::initializer_list<juce::Component*>{&title, &pan, &tune, &decay, &hint})
		addAndMakeVisible(child);
}

void StepControls::show(const Track& rack)
{
	const auto& steps = context.selection.steps;
	const auto* note = steps.empty() ? nullptr : find_note(context.project, steps.front());

	if (note == nullptr)
		return;

	const auto count = juce::String(steps.size()) + (steps.size() == 1 ? " step" : " steps");
	const auto same_sound = std::ranges::all_of(steps, [&](const Step& step) { return step.pitch == steps.front().pitch; });
	const auto sound = std::ranges::find_if(rack.sounds, [&](const Track& candidate) { return candidate.sample.pitch == steps.front().pitch; });

	title.setText(same_sound && sound != rack.sounds.end() ? sound->name + ", " + count : count, juce::dontSendNotification);
	pan.show(note->pan);
	tune.show(note->tune);
	decay.show(note->decay * PERCENT);
}

void StepControls::paint(juce::Graphics& graphics)
{
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawVerticalLine(0, 0.0f, (float) getHeight());
}

void StepControls::resized()
{
	auto area = getLocalBounds().reduced(PADDING);
	title.setBounds(area.removeFromTop(TITLE_HEIGHT));

	auto knobs = area.removeFromTop(KNOB_HEIGHT);
	const auto width = knobs.getWidth() / KNOBS;

	for (auto* knob : {&pan, &tune, &decay})
		knob->setBounds(knobs.removeFromLeft(width));

	area.removeFromTop(GAP);
	hint.setBounds(area.removeFromTop(HINT_HEIGHT));
}
