#pragma once

#include "core/app_context.h"
#include "ui/drum_rack/pattern_bar.h"
#include "ui/drum_rack/sound_controls.h"
#include "ui/drum_rack/sound_row.h"
#include "ui/drum_rack/step_controls.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>

class DrumRackView : public juce::Component, public juce::FileDragAndDropTarget
{
public:
	explicit DrumRackView(AppContext& context);

	void update();

	void paint(juce::Graphics& graphics) override;
	void resized() override;
	bool isInterestedInFileDrag(const juce::StringArray& files) override;
	void fileDragMove(const juce::StringArray& files, int x, int y) override;
	void fileDragExit(const juce::StringArray& files) override;
	void filesDropped(const juce::StringArray& files, int x, int y) override;

	std::function<void(const juce::StringArray&)> on_unreadable_files;

private:
	const Track* find_rack() const;
	const Track* find_sound(const Track& rack) const;
	const Pattern* find_pattern(const Track& rack) const;
	void follow_selected_clip();
	void show_playing_step();
	void refresh();
	void sync_rows(const Track& rack);
	void layout_rows();
	TrackId sound_under(int x, int y) const;
	void show_drop(bool dragging, TrackId target);
	void add_files(const juce::StringArray& paths);
	void replace(TrackId sound, const juce::File& file);
	void choose_files();
	void show_pan_menu();

	AppContext& context;
	TrackId shown_rack;
	PatternId shown_pattern;
	TrackId shown_sound;
	juce::Label title;
	PatternBar pattern_bar;
	juce::TextButton add_button{"+ Add sounds"};
	juce::TextButton pan_button{"Pan Kit"};
	juce::Viewport viewport;
	juce::Component list;
	std::map<TrackId, std::unique_ptr<SoundRow>> rows;
	SoundControls controls;
	StepControls step_controls;
	std::unique_ptr<juce::FileChooser> file_chooser;
	bool files_dragged = false;
	int shown_project_revision = -1;
	int shown_selection_revision = -1;
};
