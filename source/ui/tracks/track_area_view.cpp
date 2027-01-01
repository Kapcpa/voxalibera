#include "ui/tracks/track_area_view.h"

#include "ui/theme.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr int ADD_BUTTON_MARGIN = 4;
}

TrackAreaView::TrackAreaView(AppContext& context) : context(context), ruler(context, viewport), tracks(context, viewport)
{
	add_track_button.setWantsKeyboardFocus(false);
	add_track_button.onClick = [this] {
		if (on_add_track)
			on_add_track();
	};

	tracks.on_show_plugins = [this](TrackId id) {
		if (on_show_plugins)
			on_show_plugins(id);
	};
	tracks.on_edit = [this](TrackId id) {
		if (on_edit_track)
			on_edit_track(id);
	};

	addAndMakeVisible(ruler);
	addAndMakeVisible(add_track_button);
	addAndMakeVisible(tracks);
}

void TrackAreaView::update()
{
	follow_playhead();
	show_changes();
	tracks.show_automated_values();
	tracks.show_midi_activity();
}

void TrackAreaView::show_changes()
{
	const auto structure_changed = context.project.revision != shown_project_revision || context.selection.revision != shown_selection_revision;

	if (structure_changed) {
		tracks.sync();
		++viewport.revision;
	}

	if (viewport.revision != shown_viewport_revision) {
		shown_project_revision = context.project.revision;
		shown_selection_revision = context.selection.revision;
		shown_viewport_revision = viewport.revision;
		tracks.layout_rows();
		ruler.repaint();
		return;
	}

	const auto position = context.engine.transport.position();

	if (position != shown_position || context.peaks.revision != shown_peaks_revision) {
		shown_position = position;
		shown_peaks_revision = context.peaks.revision;
		tracks.repaint_timeline();
	}
}

void TrackAreaView::toggle_selected_lanes()
{
	const auto& selection = context.selection;

	if (context.project.shows_buses) {
		context.tracks.toggle_selected(&Track::expanded, "Expand Track");
		return;
	}

	if (selection.master)
		show_automation(MASTER_TRACK);
	else if (const auto bus = std::ranges::find_if(selection.tracks, [this](TrackId id) { return context.project.is_bus(id); }); bus != selection.tracks.end())
		show_automation(*bus);
	else
		context.tracks.toggle_selected(&Track::expanded, "Expand Track");
}

void TrackAreaView::show_automation(TrackId id)
{
	const auto* track = context.project.find_track(id);

	if (track == nullptr || context.project.find_rack_of(id) != nullptr)
		return;

	if (!context.project.shows_buses && (id == MASTER_TRACK || context.project.is_bus(id)))
		context.toggle_buses();

	if (!track->expanded)
		context.tracks.toggle(id, &Track::expanded, "Expand Track");

	context.selection.select_only(id);
	tracks.reveal(id);
}

void TrackAreaView::follow_playhead()
{
	const auto playing = context.engine.transport.is_playing();
	const auto jumped = context.engine.transport.position() != shown_position;

	if ((!playing && !jumped) || tracks.timeline_view().getWidth() <= 0)
		return;

	viewport.follow_playhead(tracks.timeline_view().playhead_beat(), tracks.timeline_view().getWidth(), playing);
}

void TrackAreaView::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
	viewport.follow_wheel(event, wheel, tracks.timeline_view().getX());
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

	tracks.setBounds(area);
	++viewport.revision;
}
