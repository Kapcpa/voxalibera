#include "ui/timeline/timeline_layout.h"

#include "core/automation/parameter_automation.h"
#include "core/project/takes.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float CLIP_MARGIN = 3.0f;
	constexpr double MIN_GRID_LINE_SPACING = 6.0;
	constexpr double WHEEL_SCROLL_PIXELS = 240.0;
	constexpr double WHEEL_ZOOM_SPEED = 2.0;
	constexpr double FOLLOW_RIGHT_EDGE = 0.9;
	constexpr double FOLLOW_LEFT_MARGIN = 0.1;
}

int track_height(const Track& track)
{
	return TimelineViewport::TRACK_HEIGHT + (shows_lanes(track) ? lane_count(track) * TimelineViewport::LANE_HEIGHT : 0) + automation_height(track);
}

int automation_height(const Track& track)
{
	if (!track.expanded)
		return 0;

	return (int) shown_automation(track).size() * TimelineViewport::AUTOMATION_HEIGHT + TimelineViewport::ADD_AUTOMATION_HEIGHT;
}

std::vector<const Track*> shown_tracks(const Project& project)
{
	std::vector<const Track*> shown;

	for (const auto& track : project.tracks)
		shown.push_back(&track);

	if (!project.shows_buses)
		return shown;

	for (const auto& bus : project.buses)
		shown.push_back(&bus);

	shown.push_back(&project.master);
	return shown;
}

int rows_height(const Project& project)
{
	auto height = TimelineViewport::BUSES_ROW_HEIGHT;

	for (const auto* track : shown_tracks(project))
		height += track_height(*track);

	return height;
}

void TimelineViewport::zoom_around(double x, double factor)
{
	const auto anchor_beat = x_to_beat(x);
	pixels_per_beat = std::clamp(pixels_per_beat * factor, MIN_PIXELS_PER_BEAT, MAX_PIXELS_PER_BEAT);
	first_beat = std::max(0.0, anchor_beat - x / pixels_per_beat);
	++revision;
}

void TimelineViewport::scroll_beats(double beats)
{
	first_beat = std::max(0.0, first_beat + beats);
	++revision;
}

void TimelineViewport::follow_wheel(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel, double left)
{
	if (event.mods.isCommandDown()) {
		zoom_around(event.position.x - left, std::exp(wheel.deltaY * WHEEL_ZOOM_SPEED));
		return;
	}

	const auto sideways = std::abs(wheel.deltaX) > std::abs(wheel.deltaY);

	if (event.mods.isShiftDown() || sideways) {
		scroll_beats(-(sideways ? wheel.deltaX : wheel.deltaY) * WHEEL_SCROLL_PIXELS / pixels_per_beat);
		return;
	}

	scroll_y -= (int) (wheel.deltaY * WHEEL_SCROLL_PIXELS);
	++revision;
}

void TimelineViewport::follow_playhead(double beat, int width, bool playing)
{
	const auto x = beat_to_x(beat);

	if (x >= 0.0 && x <= (playing ? width * FOLLOW_RIGHT_EDGE : (double) width))
		return;

	first_beat = std::max(0.0, beat - width * FOLLOW_LEFT_MARGIN / pixels_per_beat);
	++revision;
}

double TimelineLayout::sample_rate() const
{
	return timeline_rate(context.project, context.engine.sample_rate.load());
}

std::int64_t TimelineLayout::grid_step() const
{
	return grid_step_ticks(context.project.grid, context.project.tempo.signature, viewport.pixels_per_beat);
}

double TimelineLayout::snap(double beat, const juce::ModifierKeys& modifiers) const
{
	if (!context.project.grid.snap || modifiers.isCommandDown())
		return beat;

	return snap_to_grid(beat, grid_step(), context.project.tempo.signature);
}

std::int64_t TimelineLayout::tick_at(int x, const juce::ModifierKeys& modifiers) const
{
	return std::llround(std::max(0.0, snap(viewport.x_to_beat(x), modifiers)) * TICKS_PER_BEAT);
}

float TimelineLayout::tick_to_x(std::int64_t tick) const
{
	return (float) viewport.beat_to_x((double) tick / TICKS_PER_BEAT);
}

std::vector<GridLine> TimelineLayout::visible_grid_lines(int width) const
{
	const auto& signature = context.project.tempo.signature;
	const auto step = grid_step();
	const auto pixels_per_step = (double) step / TICKS_PER_BEAT * viewport.pixels_per_beat;
	const auto drawn_step = pixels_per_step >= MIN_GRID_LINE_SPACING ? step : grid_step_ticks(Grid{}, signature, viewport.pixels_per_beat);

	return grid_lines(viewport.first_beat, viewport.x_to_beat(width), drawn_step, signature);
}

double TimelineLayout::sample_to_x(std::int64_t sample) const
{
	const auto rate = sample_rate();
	return rate > 0.0 ? viewport.beat_to_x((double) sample / samples_per_beat(context.project.tempo, rate)) : 0.0;
}

std::int64_t TimelineLayout::sample_at(int x, const juce::ModifierKeys& modifiers) const
{
	return std::llround(std::max(0.0, snap(viewport.x_to_beat(x), modifiers)) * samples_per_beat(context.project.tempo, sample_rate()));
}

std::int64_t TimelineLayout::clip_position_at(size_t track_index, int x, const juce::ModifierKeys& modifiers) const
{
	return context.project.tracks[track_index].kind == TrackKind::instrument ? tick_at(x, modifiers) : sample_at(x, modifiers);
}

int TimelineLayout::track_top(size_t track_index) const
{
	const auto tracks = shown_tracks(context.project);
	auto top = -viewport.scroll_y;

	for (size_t index = 0; index < std::min(track_index, tracks.size()); ++index)
		top += track_height(*tracks[index]);

	if (track_index >= context.project.tracks.size())
		top += TimelineViewport::BUSES_ROW_HEIGHT;

	return top + (int) (track_index - std::min(track_index, tracks.size())) * TimelineViewport::TRACK_HEIGHT;
}

int TimelineLayout::tracks_bottom() const
{
	return track_top(context.project.tracks.size()) - TimelineViewport::BUSES_ROW_HEIGHT;
}

int TimelineLayout::lane_top(size_t track_index, int lane) const
{
	return track_top(track_index) + TimelineViewport::TRACK_HEIGHT + lane * TimelineViewport::LANE_HEIGHT;
}

int TimelineLayout::automation_top(size_t track_index, size_t lane) const
{
	const auto& track = *shown_tracks(context.project)[track_index];
	return track_top(track_index) + track_height(track) - automation_height(track) + (int) lane * TimelineViewport::AUTOMATION_HEIGHT;
}

juce::Rectangle<float> TimelineLayout::clip_area(size_t track_index, std::int64_t start, std::int64_t length) const
{
	const auto top = (float) track_top(track_index) + CLIP_MARGIN;
	const auto left = (float) sample_to_x(start);
	return {left, top, (float) sample_to_x(start + length) - left, (float) TimelineViewport::TRACK_HEIGHT - 2.0f * CLIP_MARGIN};
}

juce::Rectangle<float> TimelineLayout::note_clip_area(size_t track_index, std::int64_t start, std::int64_t length) const
{
	const auto top = (float) track_top(track_index) + CLIP_MARGIN;
	const auto left = tick_to_x(start);
	return {left, top, tick_to_x(start + length) - left, (float) TimelineViewport::TRACK_HEIGHT - 2.0f * CLIP_MARGIN};
}

juce::Rectangle<float> TimelineLayout::lane_clip_area(size_t track_index, int lane, std::int64_t start, std::int64_t length) const
{
	const auto top = (float) lane_top(track_index, lane) + CLIP_MARGIN;
	const auto in_ticks = context.project.tracks[track_index].kind == TrackKind::instrument;
	const auto to_x = [&](std::int64_t position) { return in_ticks ? tick_to_x(position) : (float) sample_to_x(position); };
	const auto left = to_x(start);
	return {left, top, to_x(start + length) - left, (float) TimelineViewport::LANE_HEIGHT - 2.0f * CLIP_MARGIN};
}

std::optional<ClipUnder> TimelineLayout::clip_at(juce::Point<int> position) const
{
	const auto& tracks = context.project.tracks;

	for (size_t index = 0; index < tracks.size(); ++index)
		for (const auto& clip : tracks[index].clips)
			if (const auto area = clip_area(index, clip.start, clip.length); clip.active && area.contains(position.toFloat()))
				return ClipUnder{clip.id, area};

	for (size_t index = 0; index < tracks.size(); ++index)
		for (const auto& clip : tracks[index].pattern_clips)
			if (const auto area = note_clip_area(index, clip.start, clip.length); area.contains(position.toFloat()))
				return ClipUnder{clip.id, area};

	for (size_t index = 0; index < tracks.size(); ++index)
		for (const auto& clip : tracks[index].midi_clips)
			if (const auto area = note_clip_area(index, clip.start, clip.length); clip.active && area.contains(position.toFloat()))
				return ClipUnder{clip.id, area};

	return std::nullopt;
}

std::optional<ClipUnder> TimelineLayout::lane_clip_at(juce::Point<int> position) const
{
	const auto lane = lane_at(position.y);

	if (!lane)
		return std::nullopt;

	const auto under = [&](const auto& clips) -> std::optional<ClipUnder> {
		for (const auto& clip : clips)
			if (const auto area = lane_clip_area(lane->track_index, clip.lane, clip.start, clip.length); clip.lane == lane->lane && area.contains(position.toFloat()))
				return ClipUnder{clip.id, area};

		return std::nullopt;
	};

	const auto& track = context.project.tracks[lane->track_index];
	return track.kind == TrackKind::instrument ? under(track.midi_clips) : under(track.clips);
}

std::optional<LaneUnder> TimelineLayout::lane_at(int y) const
{
	const auto index = track_index_at(y);
	const auto& tracks = context.project.tracks;

	if (index < 0 || index >= (int) tracks.size() || !shows_lanes(tracks[(size_t) index]))
		return std::nullopt;

	const auto below_comp = y - track_top((size_t) index) - TimelineViewport::TRACK_HEIGHT;
	const auto lane = below_comp / TimelineViewport::LANE_HEIGHT;

	if (below_comp < 0 || lane >= lane_count(tracks[(size_t) index]))
		return std::nullopt;

	return LaneUnder{(size_t) index, lane};
}

int TimelineLayout::track_index_at(int y) const
{
	const auto tracks = shown_tracks(context.project);

	if (y < -viewport.scroll_y)
		return -1;

	for (size_t index = 0; index < tracks.size(); ++index)
		if (y < track_top(index) + track_height(*tracks[index]))
			return (int) index;

	return (int) tracks.size() + (y - track_top(tracks.size())) / TimelineViewport::TRACK_HEIGHT;
}
