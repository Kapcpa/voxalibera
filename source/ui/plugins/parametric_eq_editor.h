#pragma once

#include "ui/plugins/effect_editor.h"
#include "ui/plugins/eq_graph.h"

class ParametricEqEditor : public EffectEditor
{
public:
	ParametricEqEditor(ParametricEq& eq, const juce::String& title);

	void update() override;
	void paint(juce::Graphics& graphics) override;
	void resized() override;

private:
	struct Knob
	{
		juce::Label name;
		juce::Slider slider;
	};

	void add_knob(Knob& knob, const juce::String& name, const BuiltinParameterInfo& info);
	void edit_band(Knob& knob, BuiltinParameter& (*parameter)(const EqBand& band));
	void show_band();
	juce::Rectangle<int> controls_panel() const;

	ParametricEq& eq;
	juce::String title;
	EqGraph graph;
	juce::Label shape_name;
	juce::ComboBox shape;
	Knob frequency;
	Knob gain;
	Knob q;
	Knob output;
	bool shows_automation = false;
};
