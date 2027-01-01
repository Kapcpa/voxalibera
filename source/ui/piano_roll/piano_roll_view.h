#pragma once

#include "ui/piano_roll/note_grid.h"
#include "ui/piano_roll/piano_keys.h"
#include "ui/piano_roll/velocity_lane.h"
#include "ui/timeline/ruler_view.h"

class PianoRollView : public juce::Component
{
public:
	explicit PianoRollView(AppContext& context);

	void update();
	ClipId clip() const { return isVisible() ? shown_clip : ClipId{}; }
	void nudge_selected(int grid_steps, int semitones);
	void duplicate_selected();
	void quantize();

	void paint(juce::Graphics& graphics) override;
	void resized() override;
	void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

private:
	ClipId find_clip() const;
	ClipId playing_over(const MidiClip& silent) const;
	TrackId find_track() const;
	std::int64_t playhead_tick() const;
	void set_up_slides();
	void set_up_strength();
	void show_slides();
	void show_velocity();
	void show_clip(ClipId id);
	void fit_to_clip(const MidiClip& clip);
	void follow_playhead();
	void limit_scroll();
	void refresh();
	juce::String describe_clip() const;

	AppContext& context;
	TimelineViewport viewport;
	ClipId shown_clip;
	TrackId followed_track;
	NoteLayout layout;
	juce::Label title;
	juce::TextButton slide_button{"Slide"};
	juce::Slider bend_range{juce::Slider::LinearBarVertical, juce::Slider::TextBoxBelow};
	juce::TextButton quantize_button{"Quantize"};
	juce::Slider strength{juce::Slider::LinearBarVertical, juce::Slider::TextBoxBelow};
	juce::TextButton new_clip_button{"+ New Clip"};
	RulerView ruler;
	PianoKeys keys;
	NoteGrid grid;
	VelocityLane velocities;
	juce::Label velocity_label;
	bool fits_clip = false;
	int shown_project_revision = -1;
	int shown_selection_revision = -1;
	int shown_viewport_revision = -1;
	std::int64_t shown_position = -1;
};
