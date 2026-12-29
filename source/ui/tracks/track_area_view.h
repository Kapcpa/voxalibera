#pragma once

#include "core/app_context.h"
#include "ui/tracks/bus_section_bar.h"
#include "ui/tracks/ruler_view.h"
#include "ui/tracks/track_list_view.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

class TrackAreaView : public juce::Component
{
public:
	explicit TrackAreaView(AppContext& context);

	void update();
	void toggle_selected_lanes();
	void paint(juce::Graphics& graphics) override;
	void resized() override;
	void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

	std::function<void()> on_add_track;
	std::function<void(TrackId)> on_show_plugins;
	std::function<void(TrackId)> on_edit_track;

private:
	void show_changes();
	void show_buses(bool visible);
	void show_bus_bar();
	void follow_playhead();

	AppContext& context;
	TimelineViewport viewport;
	TrackRows ruler_rows;
	RulerView ruler;
	TrackListView tracks;
	BusSectionBar bus_bar;
	TrackListView buses;
	juce::TextButton add_track_button{"+ Track"};
	bool shows_buses = false;
	int shown_project_revision = -1;
	int shown_selection_revision = -1;
	int shown_viewport_revision = -1;
	std::int64_t shown_position = -1;
	int shown_peaks_revision = -1;
};
