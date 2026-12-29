#include "ui/plugins/parametric_eq_editor.h"

#include "ui/plugins/effect_controls.h"
#include "ui/theme.h"

#include <algorithm>

namespace
{
	using namespace effect_layout;

	constexpr int WIDTH = 680;
	constexpr int GRAPH_HEIGHT = 280;
	constexpr int PANEL_HEIGHT = KNOB_HEIGHT + 2 * PADDING;
	constexpr int SHAPE_WIDTH = 112;
	constexpr auto NO_BAND = "No band";
}

ParametricEqEditor::ParametricEqEditor(ParametricEq& eq, const juce::String& title) : eq(eq), title(title), graph(eq)
{
	const auto& band = eq.bands().front();

	graph.on_change = [this] { show_band(); };
	addAndMakeVisible(graph);

	style_control_name(shape_name, "Shape");
	shape_name.setJustificationType(juce::Justification::centred);
	addAndMakeVisible(shape_name);

	for (int choice = (int) EqShape::bell; choice < band.shape_choice.info.choices.size(); ++choice)
		shape.addItem(band.shape_choice.info.choices[choice], choice);

	shape.setTextWhenNothingSelected(NO_BAND);
	shape.onChange = [this] {
		if (const auto selected = graph.selected_band(); selected && shape.getSelectedId() > 0) {
			this->eq.set_shape(*selected, (EqShape) shape.getSelectedId());
			show_band();
		}
	};
	addAndMakeVisible(shape);

	add_knob(frequency, "Frequency", band.frequency.info);
	add_knob(gain, "Gain", band.gain.info);
	add_knob(q, "Q", band.q.info);
	add_knob(output, "Output", eq.output().info);

	edit_band(frequency, [](const EqBand& edited) -> BuiltinParameter& { return edited.frequency; });
	edit_band(gain, [](const EqBand& edited) -> BuiltinParameter& { return edited.gain; });
	edit_band(q, [](const EqBand& edited) -> BuiltinParameter& { return edited.q; });

	output.slider.setValue(eq.output().value(), juce::dontSendNotification);
	output.slider.onValueChange = [this] { this->eq.set_parameter(this->eq.output(), (float) output.slider.getValue()); };

	show_band();
	setSize(WIDTH, HEADER_HEIGHT + GRAPH_HEIGHT + PANEL_HEIGHT + 3 * PADDING);
}

void ParametricEqEditor::add_knob(Knob& knob, const juce::String& name, const BuiltinParameterInfo& info)
{
	style_control_name(knob.name, name);
	knob.name.setJustificationType(juce::Justification::centred);
	style_knob(knob.slider, info);
	knob.slider.setValue(info.default_value, juce::dontSendNotification);
	addAndMakeVisible(knob.name);
	addAndMakeVisible(knob.slider);
}

void ParametricEqEditor::edit_band(Knob& knob, BuiltinParameter& (*parameter)(const EqBand& band))
{
	knob.slider.onValueChange = [this, &knob, parameter] {
		if (const auto selected = graph.selected_band()) {
			eq.set_parameter(parameter(eq.bands()[*selected]), (float) knob.slider.getValue());
			graph.repaint();
		}
	};
}

void ParametricEqEditor::update()
{
	const auto automated = std::ranges::any_of(eq.parameters(), [](const auto& parameter) { return parameter->is_automated(); });

	if (automated || shows_automation)
		show_band();

	shows_automation = automated;
	output.slider.setEnabled(!eq.output().is_automated());

	if (!output.slider.isMouseButtonDown())
		output.slider.setValue(eq.output().value(), juce::dontSendNotification);
}

void ParametricEqEditor::show_band()
{
	const auto selected = graph.selected_band();
	const auto adjustable = [&](const BuiltinParameter& parameter) { return !parameter.is_automated(); };
	shape.setEnabled(selected && adjustable(eq.bands()[*selected].shape_choice));
	frequency.slider.setEnabled(selected && adjustable(eq.bands()[*selected].frequency));
	q.slider.setEnabled(selected && adjustable(eq.bands()[*selected].q));
	gain.slider.setEnabled(selected && eq.bands()[*selected].has_gain() && adjustable(eq.bands()[*selected].gain));
	graph.repaint();

	if (!selected) {
		shape.setSelectedId(0, juce::dontSendNotification);
		return;
	}

	const auto& band = eq.bands()[*selected];
	shape.setSelectedId((int) band.shape(), juce::dontSendNotification);
	frequency.slider.setValue(band.frequency.value(), juce::dontSendNotification);
	gain.slider.setValue(band.gain.value(), juce::dontSendNotification);
	q.slider.setValue(band.q.value(), juce::dontSendNotification);
}

juce::Rectangle<int> ParametricEqEditor::controls_panel() const
{
	return getLocalBounds().reduced(PADDING).removeFromBottom(PANEL_HEIGHT);
}

void ParametricEqEditor::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::WINDOW_BACKGROUND);
	paint_effect_header(graphics, getLocalBounds().removeFromTop(HEADER_HEIGHT), title);
	paint_effect_panel(graphics, controls_panel());
}

void ParametricEqEditor::resized()
{
	graph.setBounds(getLocalBounds().withTrimmedTop(HEADER_HEIGHT).reduced(PADDING).removeFromTop(GRAPH_HEIGHT));

	auto controls = controls_panel().reduced(PADDING);
	auto shape_area = controls.removeFromLeft(SHAPE_WIDTH);
	shape_name.setBounds(shape_area.removeFromTop(NAME_HEIGHT));
	shape.setBounds(shape_area.withSizeKeepingCentre(SHAPE_WIDTH, CHOICE_HEIGHT));

	const auto place = [](Knob& knob, juce::Rectangle<int> area) {
		knob.name.setBounds(area.removeFromTop(NAME_HEIGHT));
		knob.slider.setBounds(area);
	};

	place(output, controls.removeFromRight(KNOB_WIDTH));

	for (auto* knob : {&frequency, &gain, &q}) {
		controls.removeFromLeft(KNOB_GAP);
		place(*knob, controls.removeFromLeft(KNOB_WIDTH));
	}
}
