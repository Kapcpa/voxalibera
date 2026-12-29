#pragma once

#include "core/app_context.h"
#include "ui/tracks/automation_add_row.h"
#include "ui/tracks/automation_lane.h"
#include "ui/tracks/automation_lane_header.h"
#include "ui/tracks/timeline_view.h"
#include "ui/tracks/track_header.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>

class TrackListView : public juce::Component
{
public:
	TrackListView(AppContext& context, const TimelineViewport& viewport, TrackRows::Kind kind);

	void sync();
	void layout_rows();
	void show_automated_values();
	void scroll(int pixels) { rows.scroll_y += pixels; }
	void repaint_timeline() { timeline.repaint(); }
	const TimelineView& timeline_view() const { return timeline; }
	int content_height() const { return rows.height(context.project); }

	void paint(juce::Graphics& graphics) override;
	void paintOverChildren(juce::Graphics& graphics) override;
	void resized() override;

	std::function<void(TrackId)> on_show_plugins;
	std::function<void(TrackId)> on_edit;

private:
	struct LaneViews
	{
		ParameterAddress address;
		std::unique_ptr<AutomationLaneHeader> header;
		std::unique_ptr<AutomationLane> lane;
	};

	void sync_headers();
	void sync_automation();
	void sync_add_rows();
	LaneViews& lane_views(TrackId track, const ParameterAddress& address);
	void layout_automation(size_t track_index);
	void layout_headers();
	size_t gap_at(int y) const;
	void show_reorder_gap(int y);
	void drop_track(TrackId id, int y);

	AppContext& context;
	TrackRows rows;
	TimelineLayout layout;
	TimelineView timeline;
	juce::Component header_column;
	std::map<TrackId, std::unique_ptr<TrackHeader>> headers;
	std::vector<LaneViews> automation_lanes;
	std::map<TrackId, std::unique_ptr<AutomationAddRow>> automation_add_rows;
	std::optional<size_t> reorder_gap;
};
