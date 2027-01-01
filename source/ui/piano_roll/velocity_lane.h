#pragma once

#include "ui/piano_roll/note_layout.h"

#include <optional>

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
	enum class GestureKind
	{
		undecided,
		velocity,
		line,
	};

	struct LaneGesture
	{
		GestureKind kind = GestureKind::undecided;
		NoteId note;
		juce::Line<float> line;
	};

	float top_of(float velocity) const;
	float bar_range() const;
	const Note* note_at(juce::Point<float> position) const;
	float velocity_at(float y) const;
	void choose_kind(const juce::MouseEvent& event);
	void draw_line(const juce::MouseEvent& event);

	AppContext& context;
	const NoteLayout& layout;
	std::optional<LaneGesture> gesture;
};
