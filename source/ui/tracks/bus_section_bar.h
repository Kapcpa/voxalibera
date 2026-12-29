#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

class BusSectionBar : public juce::Component
{
public:
	static constexpr int HEIGHT = 24;

	BusSectionBar();

	void show(bool is_expanded, bool has_automation);
	void paint(juce::Graphics& graphics) override;
	void mouseEnter(const juce::MouseEvent& event) override;
	void mouseExit(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;

	std::function<void()> on_toggle;

private:
	bool expanded = false;
	bool automated = false;
	bool hovered = false;
};
