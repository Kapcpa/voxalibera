#pragma once

#include "core/app_context.h"
#include "ui/automation/automation_add_row.h"
#include "ui/automation/automation_lane.h"
#include "ui/automation/automation_lane_header.h"
#include "ui/timeline/timeline_view.h"
#include "ui/tracks/buses_row.h"
#include "ui/tracks/track_header.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>

class TrackListView : public juce::Component
{
public:
	TrackListView(AppContext& context, TimelineViewport& viewport);

	void sync();
	void layout_rows();
	void show_automated_values();
	void show_midi_activity();
	void reveal(TrackId id);
	void repaint_timeline() { timeline.repaint(); }
	void open_notes_with(std::function<void()> open) { timeline.open_notes_with(std::move(open)); }
	const TimelineView& timeline_view() const { return timeline; }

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
	TimelineViewport& viewport;
	TimelineLayout layout;
	TimelineView timeline;
	juce::Component header_column;
	BusesRow buses_row;
	std::map<TrackId, std::unique_ptr<TrackHeader>> headers;
	std::vector<LaneViews> automation_lanes;
	std::map<TrackId, std::unique_ptr<AutomationAddRow>> automation_add_rows;
	std::optional<size_t> reorder_gap;
};
