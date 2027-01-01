#pragma once

#include "ui/piano_roll/key_audition.h"
#include "ui/piano_roll/note_layout.h"

#include <functional>
#include <optional>
#include <vector>

class VelocityLane : public juce::Component
{
public:
	static constexpr int HEIGHT = 80;

	VelocityLane(AppContext& context, const NoteLayout& layout);

	std::function<void(const std::vector<NoteId>&)> on_point;
	juce::String describe_pointed() const;
	bool is_pointing() const { return !pointed.empty(); }

	void paint(juce::Graphics& graphics) override;
	void mouseDown(const juce::MouseEvent& event) override;
	void mouseDrag(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;
	void mouseMove(const juce::MouseEvent& event) override;
	void mouseExit(const juce::MouseEvent& event) override;

private:
	enum class GestureKind
	{
		paint,
		move_selected,
	};

	struct LaneGesture
	{
		GestureKind kind = GestureKind::paint;
		juce::Point<float> reached;
		std::vector<NoteVelocity> painted;
	};

	float top_of(float velocity) const;
	float bar_range() const;
	float velocity_at(float y) const;
	bool is_selected(const Note& note) const;
	bool has_group() const;
	std::vector<const Note*> notes_under(float x) const;
	void point_at(float x);
	void paint_to(juce::Point<float> position);
	void play_pointed();
	void paint_bar(juce::Graphics& graphics, const MidiClip& clip, const Track& track, const Note& note) const;

	AppContext& context;
	const NoteLayout& layout;
	KeyAudition audition;
	std::optional<LaneGesture> gesture;
	std::vector<NoteId> pointed;
};
