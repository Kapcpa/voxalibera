#pragma once

#include "ui/piano_roll/note_layout.h"

class VelocityLane : public juce::Component
{
public:
	static constexpr int HEIGHT = 56;

	VelocityLane(AppContext& context, const NoteLayout& layout);

	void paint(juce::Graphics& graphics) override;
	void mouseDown(const juce::MouseEvent& event) override;
	void mouseDrag(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;
	void mouseMove(const juce::MouseEvent& event) override;

private:
	float top_of(float velocity) const;
	float bar_range() const;
	const Note* note_at(juce::Point<float> position) const;

	AppContext& context;
	const NoteLayout& layout;
	NoteId grabbed;
};
