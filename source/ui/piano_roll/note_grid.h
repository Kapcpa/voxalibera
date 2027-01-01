#pragma once

#include "ui/piano_roll/key_audition.h"
#include "ui/piano_roll/note_layout.h"

#include <optional>
#include <vector>

class NoteGrid : public juce::Component
{
public:
	NoteGrid(AppContext& context, const NoteLayout& layout);

	void point_at(const std::vector<NoteId>& notes);

	void paint(juce::Graphics& graphics) override;
	void mouseDown(const juce::MouseEvent& event) override;
	void mouseDrag(const juce::MouseEvent& event) override;
	void mouseUp(const juce::MouseEvent& event) override;
	void mouseMove(const juce::MouseEvent& event) override;

private:
	enum class Zone
	{
		body,
		start,
		end,
	};

	struct NoteGesture
	{
		Zone zone = Zone::body;
		Note grabbed;
		std::int64_t start = 0;
		double grab_tick = 0.0;
		bool added = false;
		bool moved_sideways = false;
	};

	struct BandGesture
	{
		juce::Rectangle<float> area;
		std::vector<ClipNoteId> selected_before;
	};

	void paint_rows(juce::Graphics& graphics) const;
	void paint_grid(juce::Graphics& graphics) const;
	void paint_notes(juce::Graphics& graphics, const MidiClip& clip, const Track& track) const;
	void paint_slides(juce::Graphics& graphics, const MidiClip& clip) const;
	void paint_outside(juce::Graphics& graphics, const MidiClip& clip) const;
	void paint_playhead(juce::Graphics& graphics) const;
	Zone zone_at(juce::Point<float> position, const MidiClip& clip, const Note& note) const;
	void add_note(const juce::MouseEvent& event, const MidiClip& clip);
	void grab_note(const juce::MouseEvent& event, const MidiClip& clip, const Note& note);
	void drag_band(const juce::MouseEvent& event);
	void drag_body(const juce::MouseEvent& event);
	void drag_edge(const juce::MouseEvent& event);
	void play(int pitch, float velocity);
	void show_cursor(juce::Point<float> position);

	AppContext& context;
	const NoteLayout& layout;
	KeyAudition audition;
	std::optional<NoteGesture> gesture;
	std::optional<BandGesture> band;
	std::vector<NoteId> pointed;
	bool added_with_last_click = false;
};
