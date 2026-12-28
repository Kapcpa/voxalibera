#pragma once

#include "engine/plugins/builtin/parametric_eq.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>

class EqGraph : public juce::Component
{
public:
	explicit EqGraph(ParametricEq& eq);

	std::optional<size_t> selected_band() const { return selected; }

	void paint(juce::Graphics& graphics) override;
	void mouseDown(const juce::MouseEvent& event) override;
	void mouseDrag(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;
	void mouseDoubleClick(const juce::MouseEvent& event) override;
	void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

	std::function<void()> on_change;

private:
	juce::Rectangle<float> plot() const;
	float x_of(float frequency) const;
	float y_of(float level_db) const;
	float frequency_at(float x) const;
	float level_at(float y) const;
	juce::Point<float> node_of(size_t band) const;
	std::optional<size_t> band_at(juce::Point<float> position) const;
	juce::Path curve(const std::function<float(float)>& response) const;

	void move_band(size_t band, juce::Point<float> position);
	void remove_band(size_t band);
	void show_menu(size_t band);
	void changed();

	void paint_grid(juce::Graphics& graphics) const;
	void paint_nodes(juce::Graphics& graphics) const;

	ParametricEq& eq;
	std::optional<size_t> selected;
	std::optional<size_t> dragged;
	juce::Point<float> grab_offset;
};
