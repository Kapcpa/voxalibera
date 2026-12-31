#include "ui/tracks/track_list_view.h"

#include "core/automation/parameter_automation.h"
#include "ui/theme.h"

#include <algorithm>

namespace
{
	constexpr float REORDER_LINE_HEIGHT = 2.0f;
	constexpr int BUS_DIVIDER_HEIGHT = 2;
	constexpr int BUSES_ROW_MARGIN = 4;
}

TrackListView::TrackListView(AppContext& context, TimelineViewport& viewport) : context(context), viewport(viewport), layout{context, viewport}, timeline(context, viewport)
{
	addAndMakeVisible(timeline);
	addAndMakeVisible(header_column);
	header_column.addAndMakeVisible(buses_row);
	buses_row.onClick = [this] { this->context.toggle_buses(); };
}

void TrackListView::sync()
{
	sync_headers();
	sync_automation();
	sync_add_rows();
	buses_row.show(context.project);
}

void TrackListView::layout_rows()
{
	viewport.scroll_y = std::clamp(viewport.scroll_y, 0, std::max(0, rows_height(context.project) - getHeight()));
	layout_headers();
	repaint();
}

void TrackListView::reveal(TrackId id)
{
	const auto tracks = shown_tracks(context.project);
	const auto found = std::ranges::find(tracks, id, &Track::id);

	if (found == tracks.end())
		return;

	const auto top = layout.track_top((size_t) (found - tracks.begin()));
	const auto below_view = top + track_height(**found) - getHeight();

	viewport.scroll_y += std::min(top, std::max(0, below_view));
	++viewport.revision;
}

void TrackListView::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::PANEL_BACKGROUND);

	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawVerticalLine(TrackHeader::WIDTH, 0.0f, (float) getHeight());
}

void TrackListView::resized()
{
	auto area = getLocalBounds();
	header_column.setBounds(area.removeFromLeft(TrackHeader::WIDTH));
	timeline.setBounds(area.withTrimmedLeft(1));
}

void TrackListView::show_automated_values()
{
	for (auto& [id, header] : headers)
		header->follow_automation();

	for (auto& views : automation_lanes)
		views.header->show_value();
}

void TrackListView::show_midi_activity()
{
	for (auto& [id, header] : headers)
		header->show_midi_activity();
}

void TrackListView::sync_headers()
{
	const auto shown_rows = shown_tracks(context.project);
	std::erase_if(headers, [&](const auto& entry) { return std::ranges::find(shown_rows, entry.first, &Track::id) == shown_rows.end(); });

	for (const auto* shown : shown_rows) {
		const auto& track = *shown;
		auto& header = headers[track.id];

		if (header == nullptr) {
			header = std::make_unique<TrackHeader>(context, track.id);
			header->on_show_plugins = [this](TrackId id) {
				if (on_show_plugins)
					on_show_plugins(id);
			};
			header->on_edit = [this](TrackId id) {
				if (on_edit)
					on_edit(id);
			};
			header->on_reorder_drag = [this](int y) { show_reorder_gap(y); };
			header->on_reorder_drop = [this](TrackId id, int y) { drop_track(id, y); };
			header_column.addAndMakeVisible(*header);
		}

		header->show(track, context.selection.contains(track.id));
	}
}

void TrackListView::sync_automation()
{
	std::vector<ParameterAddress> wanted;

	for (const auto* track : shown_tracks(context.project))
		for (const auto& address : shown_automation(*track))
			wanted.push_back(address);

	std::erase_if(automation_lanes, [&](const auto& views) { return std::ranges::find(wanted, views.address) == wanted.end(); });

	for (const auto* track : shown_tracks(context.project))
		for (const auto& address : shown_automation(*track)) {
			auto& views = lane_views(track->id, address);
			views.header->show(juce::Colour(track->colour));
			views.lane->show(juce::Colour(track->colour));
		}
}

void TrackListView::sync_add_rows()
{
	const auto tracks = shown_tracks(context.project);

	std::erase_if(automation_add_rows, [&](const auto& entry) {
		const auto track = std::ranges::find(tracks, entry.first, &Track::id);
		return track == tracks.end() || !(*track)->expanded;
	});

	for (const auto* track : shown_tracks(context.project)) {
		if (!track->expanded)
			continue;

		auto& row = automation_add_rows[track->id];

		if (row == nullptr) {
			row = std::make_unique<AutomationAddRow>(context, track->id);
			header_column.addAndMakeVisible(*row);
		}

		row->show(juce::Colour(track->colour));
	}
}

TrackListView::LaneViews& TrackListView::lane_views(TrackId track, const ParameterAddress& address)
{
	if (const auto found = std::ranges::find(automation_lanes, address, &LaneViews::address); found != automation_lanes.end())
		return *found;

	auto& views = automation_lanes.emplace_back(address, std::make_unique<AutomationLaneHeader>(context, track, address), std::make_unique<AutomationLane>(context, viewport, address));
	header_column.addAndMakeVisible(*views.header);
	timeline.addAndMakeVisible(*views.lane);
	return views;
}

void TrackListView::layout_automation(size_t track_index)
{
	const auto& track = *shown_tracks(context.project)[track_index];
	const auto shown = shown_automation(track);

	if (const auto row = automation_add_rows.find(track.id); row != automation_add_rows.end())
		row->second->setBounds(0, layout.automation_top(track_index, shown.size()), header_column.getWidth(), TimelineViewport::ADD_AUTOMATION_HEIGHT);

	for (size_t lane = 0; lane < shown.size(); ++lane) {
		auto& views = lane_views(track.id, shown[lane]);
		const auto top = layout.automation_top(track_index, lane);
		views.header->setBounds(0, top, header_column.getWidth(), TimelineViewport::AUTOMATION_HEIGHT);
		views.lane->setBounds(0, top, timeline.getWidth(), TimelineViewport::AUTOMATION_HEIGHT);
	}
}

void TrackListView::layout_headers()
{
	const auto tracks = shown_tracks(context.project);
	buses_row.setBounds(juce::Rectangle<int>(0, layout.tracks_bottom(), header_column.getWidth(), TimelineViewport::BUSES_ROW_HEIGHT).reduced(AutomationLaneHeader::PADDING, BUSES_ROW_MARGIN));

	for (size_t position = 0; position < tracks.size(); ++position) {
		const auto& track = *tracks[position];
		headers[track.id]->setBounds(0, layout.track_top(position), header_column.getWidth(), track_height(track) - automation_height(track));
		layout_automation(position);
	}
}

size_t TrackListView::gap_at(int y) const
{
	const auto& tracks = context.project.tracks;
	const auto index = layout.track_index_at(y);

	if (index < 0)
		return 0;

	if ((size_t) index >= tracks.size())
		return tracks.size();

	const auto below_middle = y - layout.track_top((size_t) index) > track_height(tracks[(size_t) index]) / 2;
	return (size_t) index + (below_middle ? 1 : 0);
}

void TrackListView::show_reorder_gap(int y)
{
	reorder_gap = context.recorder.is_recording() ? std::nullopt : std::optional<size_t>(gap_at(y));
	repaint();
}

void TrackListView::drop_track(TrackId id, int y)
{
	reorder_gap.reset();
	repaint();

	const auto from = context.project.index_of(id);

	if (from == Project::NOT_FOUND || context.recorder.is_recording())
		return;

	const auto gap = gap_at(y);
	const auto position = gap > (size_t) from ? gap - 1 : gap;

	if (position != (size_t) from)
		context.tracks.move(id, position);
}

void TrackListView::paintOverChildren(juce::Graphics& graphics)
{
	if (context.project.shows_buses) {
		graphics.setColour(theme::BUS_DIVIDER);
		graphics.fillRect(0, layout.tracks_bottom() - BUS_DIVIDER_HEIGHT / 2, getWidth(), BUS_DIVIDER_HEIGHT);
	}

	if (!reorder_gap)
		return;

	const auto y = (float) (*reorder_gap < context.project.tracks.size() ? layout.track_top(*reorder_gap) : layout.tracks_bottom()) - REORDER_LINE_HEIGHT / 2.0f;

	graphics.setColour(theme::ACCENT);
	graphics.fillRect(0.0f, y, (float) getWidth(), REORDER_LINE_HEIGHT);
}
