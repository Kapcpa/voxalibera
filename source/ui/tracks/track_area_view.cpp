#include "ui/tracks/track_area_view.h"

#include "core/project/automation.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double WHEEL_SCROLL_PIXELS = 240.0;
	constexpr double WHEEL_ZOOM_SPEED = 2.0;
	constexpr double FOLLOW_RIGHT_EDGE = 0.9;
	constexpr double FOLLOW_LEFT_MARGIN = 0.1;
	constexpr int ADD_BUTTON_MARGIN = 4;
	constexpr int LARGEST_BUS_SHARE = 2;
}

TrackAreaView::TrackAreaView(AppContext& context) : context(context), ruler(context, viewport, ruler_rows), tracks(context, viewport, TrackRows::Kind::tracks), buses(context, viewport, TrackRows::Kind::buses_and_master)
{
	add_track_button.setWantsKeyboardFocus(false);
	add_track_button.onClick = [this] {
		if (on_add_track)
			on_add_track();
	};
	bus_bar.on_toggle = [this] { show_buses(!shows_buses); };

	for (auto* list : {&tracks, &buses}) {
		list->on_show_plugins = [this](TrackId id) {
			if (on_show_plugins)
				on_show_plugins(id);
		};
		list->on_edit = [this](TrackId id) {
			if (on_edit_track)
				on_edit_track(id);
		};
	}

	addAndMakeVisible(ruler);
	addAndMakeVisible(add_track_button);
	addAndMakeVisible(tracks);
	addAndMakeVisible(bus_bar);
	addChildComponent(buses);
}

void TrackAreaView::update()
{
	follow_playhead();
	show_changes();
	tracks.show_automated_values();

	if (shows_buses)
		buses.show_automated_values();
}

void TrackAreaView::show_changes()
{
	const auto structure_changed = context.project.revision != shown_project_revision || context.selection.revision != shown_selection_revision;

	if (structure_changed) {
		tracks.sync();
		buses.sync();
		show_bus_bar();
		resized();
	}

	if (viewport.revision != shown_viewport_revision) {
		shown_project_revision = context.project.revision;
		shown_selection_revision = context.selection.revision;
		shown_viewport_revision = viewport.revision;
		tracks.layout_rows();
		buses.layout_rows();
		ruler.repaint();
		return;
	}

	const auto position = context.engine.transport.position();

	if (position != shown_position || context.peaks.revision != shown_peaks_revision) {
		shown_position = position;
		shown_peaks_revision = context.peaks.revision;
		tracks.repaint_timeline();
		buses.repaint_timeline();
	}
}

void TrackAreaView::show_buses(bool visible)
{
	shows_buses = visible;
	buses.setVisible(visible);
	show_bus_bar();
	resized();
}

void TrackAreaView::show_bus_bar()
{
	const auto& project = context.project;
	const auto has_automation = [](const Track& track) { return !automated_parameters(track).empty(); };
	bus_bar.show(shows_buses, has_automation(project.master) || std::ranges::any_of(project.buses, has_automation));
}

void TrackAreaView::toggle_selected_lanes()
{
	const auto& selection = context.selection;
	const auto bus_selected = selection.master || std::ranges::any_of(selection.tracks, [this](TrackId id) { return context.project.is_bus(id); });

	if (bus_selected && !shows_buses) {
		show_buses(true);

		if (context.project.find_track(selection.master ? MASTER_TRACK : selection.tracks.front())->expanded)
			return;
	}

	context.tracks.toggle_selected(&Track::expanded, "Expand Track");
}

void TrackAreaView::follow_playhead()
{
	const auto playing = context.engine.transport.is_playing();
	const auto jumped = context.engine.transport.position() != shown_position;

	if ((!playing && !jumped) || tracks.timeline_view().getWidth() <= 0)
		return;

	const auto x = viewport.beat_to_x(tracks.timeline_view().playhead_beat());
	const auto right_edge = playing ? tracks.timeline_view().getWidth() * FOLLOW_RIGHT_EDGE : (double) tracks.timeline_view().getWidth();

	if (x >= 0.0 && x <= right_edge)
		return;

	viewport.first_beat = std::max(0.0, tracks.timeline_view().playhead_beat() - tracks.timeline_view().getWidth() * FOLLOW_LEFT_MARGIN / viewport.pixels_per_beat);
	++viewport.revision;
}

void TrackAreaView::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
	if (event.mods.isCommandDown()) {
		viewport.zoom_around(event.position.x - (float) tracks.timeline_view().getX(), std::exp(wheel.deltaY * WHEEL_ZOOM_SPEED));
		return;
	}

	const auto horizontal = event.mods.isShiftDown() || std::abs(wheel.deltaX) > std::abs(wheel.deltaY);

	if (horizontal) {
		const auto delta = std::abs(wheel.deltaX) > std::abs(wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
		viewport.scroll_beats(-delta * WHEEL_SCROLL_PIXELS / viewport.pixels_per_beat);
		return;
	}

	auto& list = event.y >= bus_bar.getY() ? buses : tracks;
	list.scroll(-(int) (wheel.deltaY * WHEEL_SCROLL_PIXELS));
	++viewport.revision;
}

void TrackAreaView::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::PANEL_BACKGROUND);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawVerticalLine(TrackHeader::WIDTH, 0.0f, (float) getHeight());
}

void TrackAreaView::resized()
{
	auto area = getLocalBounds();
	auto top = area.removeFromTop(RulerView::HEIGHT);

	add_track_button.setBounds(top.removeFromLeft(TrackHeader::WIDTH).reduced(ADD_BUTTON_MARGIN));
	ruler.setBounds(top);

	if (shows_buses)
		buses.setBounds(area.removeFromBottom(std::min(buses.content_height(), area.getHeight() / LARGEST_BUS_SHARE)));

	bus_bar.setBounds(area.removeFromBottom(BusSectionBar::HEIGHT));
	tracks.setBounds(area);
	++viewport.revision;
}
