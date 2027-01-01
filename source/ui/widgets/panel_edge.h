#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

class PanelEdge : public juce::Component
{
public:
	static constexpr int HEIGHT = 6;

	PanelEdge();

	void mouseDown(const juce::MouseEvent& event) override;
	void mouseDrag(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;

	std::function<int()> panel_height;
	std::function<void(int)> on_resize;
	std::function<void()> on_resized;

private:
	int height_before = 0;
};
