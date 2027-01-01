#pragma once

#include "ui/piano_roll/key_audition.h"
#include "ui/piano_roll/note_layout.h"

#include <optional>

class PianoKeys : public juce::Component
{
public:
	static constexpr int WIDTH = 64;

	PianoKeys(AppContext& context, const NoteLayout& layout);

	void show_hovered(std::optional<int> pitch);

	void paint(juce::Graphics& graphics) override;
	void mouseDown(const juce::MouseEvent& event) override;
	void mouseDrag(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;

private:
	juce::Rectangle<float> area_of(int pitch) const;
	std::optional<int> key_at(juce::Point<float> position) const;
	void paint_key(juce::Graphics& graphics, int pitch) const;

	const NoteLayout& layout;
	KeyAudition audition;
	std::optional<int> hovered;
};
