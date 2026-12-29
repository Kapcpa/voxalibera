#pragma once

#include "core/app_context.h"
#include "ui/tracks/automation_add_row.h"
#include "ui/tracks/automation_lane.h"
#include "ui/tracks/automation_lane_header.h"
#include "ui/tracks/ruler_view.h"
#include "ui/tracks/timeline_view.h"
#include "ui/tracks/track_header.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>

class TrackAreaView : public juce::Component
{
public:
	explicit TrackAreaView(AppContext& context);

	void update();
	void paint(juce::Graphics& graphics) override;
	void paintOverChildren(juce::Graphics& graphics) override;
	void resized() override;
	void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

	std::function<void()> on_add_track;
	std::function<void(TrackId)> on_show_plugins;
	std::function<void(TrackId)> on_edit_track;

private:
	struct LaneViews
	{
		ParameterAddress address;
		std::unique_ptr<AutomationLaneHeader> header;
		std::unique_ptr<AutomationLane> lane;
	};

	void show_changes();
	void show_automated_values();
	void sync_headers();
	void sync_automation();
	void sync_add_rows();
	void layout_automation(size_t track_index);
	LaneViews& lane_views(TrackId track, const ParameterAddress& address);
	void layout_headers();
	void follow_playhead();
	void clamp_vertical_scroll();
	int content_height() const;
	size_t gap_at(int y) const;
	void show_reorder_gap(int y);
	void drop_track(TrackId id, int y);

	AppContext& context;
	TimelineViewport viewport;
	RulerView ruler;
	TimelineView timeline;
	juce::Component header_column;
	juce::TextButton add_track_button{"+ Track"};
	std::map<TrackId, std::unique_ptr<TrackHeader>> headers;
	std::vector<LaneViews> automation_lanes;
	std::map<TrackId, std::unique_ptr<AutomationAddRow>> automation_add_rows;
	int shown_project_revision = -1;
	int shown_selection_revision = -1;
	int shown_viewport_revision = -1;
	std::int64_t shown_position = -1;
	int shown_peaks_revision = -1;
	std::optional<size_t> reorder_gap;
};
