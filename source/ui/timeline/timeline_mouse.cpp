#include "ui/timeline/timeline_mouse.h"

#include "ui/timeline/clip_painter.h"

#include <cmath>

namespace
{
	constexpr float HANDLE_SIZE = 8.0f;
	constexpr float GAIN_DB_PER_PIXEL = 0.2f;
	constexpr float VELOCITY_PER_PIXEL = 0.5f;
}

TimelineMouse::TimelineMouse(AppContext& context, const TimelineLayout& layout) : context(context), layout(layout)
{
}

ClipZone TimelineMouse::zone_at(juce::Point<int> position, const ClipUnder& clip) const
{
	const auto point = position.toFloat();
	const auto* model_clip = context.project.find_clip(clip.id);
	const auto to_trim_left = std::abs(point.x - clip.area.getX());
	const auto to_trim_right = std::abs(point.x - clip.area.getRight());
	const auto near_edge = std::min(to_trim_left, to_trim_right) < HANDLE_SIZE;
	const auto nearest_edge = to_trim_left <= to_trim_right ? ClipZone::trim_left : ClipZone::trim_right;

	const auto in_header = point.y < clip.area.getY() + CLIP_HEADER_HEIGHT;

	if (model_clip == nullptr && in_header && context.project.find_midi_clip(clip.id) != nullptr)
		return ClipZone::gain;

	if (model_clip == nullptr)
		return near_edge ? nearest_edge : ClipZone::body;

	const auto handles = fade_handles(clip.area, model_clip->length, model_clip->fade_in, model_clip->fade_out);
	const auto to_fade_in = point.getDistanceFrom({handles.fade_in_x, handles.y});
	const auto to_fade_out = point.getDistanceFrom({handles.fade_out_x, handles.y});

	if (std::min(to_fade_in, to_fade_out) < HANDLE_SIZE)
		return to_fade_in <= to_fade_out ? ClipZone::fade_in : ClipZone::fade_out;

	if (in_header)
		return ClipZone::gain;

	if (near_edge)
		return nearest_edge;

	return ClipZone::body;
}

juce::MouseCursor TimelineMouse::cursor_at(juce::Point<int> position) const
{
	const auto clip = layout.clip_at(position);

	if (!clip)
		return juce::MouseCursor::NormalCursor;

	switch (zone_at(position, *clip)) {
		case ClipZone::fade_in:
		case ClipZone::fade_out:
		case ClipZone::trim_left:
		case ClipZone::trim_right:
			return juce::MouseCursor::LeftRightResizeCursor;
		case ClipZone::gain:
			return juce::MouseCursor::UpDownResizeCursor;
		case ClipZone::body:
			break;
	}

	return juce::MouseCursor::NormalCursor;
}

void TimelineMouse::down(const juce::MouseEvent& event)
{
	if (start_comp(event))
		return;

	const auto clip = layout.clip_at(event.getPosition());

	if (!clip) {
		select_track_at(event);
		time_selection = TimeSelectionGesture{layout.tick_at(event.x, event.mods), false};
		return;
	}

	if (layout.sample_rate() <= 0.0) {
		select_track_at(event);
		return;
	}

	if (event.mods.isShiftDown()) {
		context.selection.toggle(clip->id);
		return;
	}

	if (!context.selection.contains(clip->id))
		context.selection.select_only(clip->id);

	if (event.getNumberOfClicks() == 2 && context.project.find_midi_clip(clip->id) != nullptr) {
		open_notes(clip->id);
		return;
	}

	const auto* model_clip = context.project.find_clip(clip->id);
	const auto* midi_clip = context.project.find_midi_clip(clip->id);
	current = ClipGesture{zone_at(event.getPosition(), *clip), clip->id, start_of(clip->id), layout.viewport.x_to_beat(event.x), layout.track_index_at(event.y), model_clip != nullptr ? model_clip->gain_db : 0.0f, midi_clip != nullptr ? midi_clip->velocity_offset : 0, {}};
}

void TimelineMouse::open_notes(ClipId id)
{
	context.selection.select_only(id);

	if (on_open_notes)
		on_open_notes();
}

std::int64_t TimelineMouse::start_of(ClipId id) const
{
	if (const auto* pattern_clip = context.project.find_pattern_clip(id))
		return ticks_to_samples(pattern_clip->start, context.project.tempo, layout.sample_rate());

	if (const auto* midi_clip = context.project.find_midi_clip(id))
		return ticks_to_samples(midi_clip->start, context.project.tempo, layout.sample_rate());

	return context.project.find_clip(id)->start;
}

bool TimelineMouse::start_comp(const juce::MouseEvent& event)
{
	const auto lane = layout.lane_at(event.y);

	if (!lane || layout.sample_rate() <= 0.0)
		return false;

	const auto position = layout.clip_position_at(lane->track_index, event.x, event.mods);
	comp = CompGesture{lane->track_index, lane->lane, position, position};
	return true;
}

void TimelineMouse::finish_comp(const juce::MouseEvent& event)
{
	const auto gesture = *comp;
	comp.reset();

	if (gesture.track_index >= context.project.tracks.size())
		return;

	if (event.mouseWasDraggedSinceMouseDown() && gesture.current != gesture.grab) {
		context.clips.comp(context.project.tracks[gesture.track_index].id, gesture.lane, gesture.grab, gesture.current);
		return;
	}

	const auto clip = layout.lane_clip_at(event.getPosition());

	if (!clip)
		return;

	context.clips.choose_take(clip->id);

	if (event.getNumberOfClicks() == 2 && context.project.find_midi_clip(clip->id) != nullptr)
		open_notes(clip->id);
}

void TimelineMouse::select_track_at(const juce::MouseEvent& event)
{
	const auto index = layout.track_index_at(event.y);
	const auto tracks = shown_tracks(context.project);

	if (index < 0 || index >= (int) tracks.size() || event.y < layout.track_top((size_t) index)) {
		context.selection.clear();
		return;
	}

	if (event.mods.isShiftDown())
		context.selection.toggle(tracks[(size_t) index]->id);
	else
		context.selection.select_only(tracks[(size_t) index]->id);
}

void TimelineMouse::drag(const juce::MouseEvent& event)
{
	if (comp) {
		if (comp->track_index < context.project.tracks.size())
			comp->current = layout.clip_position_at(comp->track_index, event.x, event.mods);

		return;
	}

	if (time_selection && event.mouseWasDraggedSinceMouseDown()) {
		drag_time_selection(event);
		return;
	}

	if (!current || !event.mouseWasDraggedSinceMouseDown())
		return;

	if (current->zone == ClipZone::body)
		drag_move(event);
	else if (current->zone == ClipZone::gain)
		drag_gain(event);
	else if (current->zone == ClipZone::fade_in)
		drag_fade_in(event);
	else if (current->zone == ClipZone::fade_out)
		drag_fade_out(event);
	else if (current->zone == ClipZone::trim_left)
		drag_trim_left(event);
	else if (current->zone == ClipZone::trim_right)
		drag_trim_right(event);
}

void TimelineMouse::drag_time_selection(const juce::MouseEvent& event)
{
	const auto tick = layout.tick_at(event.x, event.mods);

	if (std::abs(tick - time_selection->grab_tick) < layout.grid_step() && !time_selection->selected)
		return;

	time_selection->selected = true;
	context.select_loop_range(time_selection->grab_tick, tick);
}

void TimelineMouse::drag_move(const juce::MouseEvent& event)
{
	const auto spacing = samples_per_beat(context.project.tempo, layout.sample_rate());
	const auto start_beat = (double) current->anchor_start / spacing + layout.viewport.x_to_beat(event.x) - current->grab_beat;
	const auto new_start = (std::int64_t) (std::max(0.0, layout.snap(start_beat, event.mods)) * spacing);

	current->move = context.clips.limit_move({new_start - current->anchor_start, layout.track_index_at(event.y) - current->grab_track}, context.engine.sample_rate.load());
}

void TimelineMouse::drag_gain(const juce::MouseEvent& event)
{
	if (context.project.find_midi_clip(current->anchor) != nullptr) {
		context.clips.set_velocity_offset(current->anchor, current->velocity_offset - juce::roundToInt((float) event.getDistanceFromDragStartY() * VELOCITY_PER_PIXEL));
		return;
	}

	const auto new_gain_db = current->gain_db - event.getDistanceFromDragStartY() * GAIN_DB_PER_PIXEL;

	context.clips.set_gain(current->anchor, new_gain_db);
}

void TimelineMouse::drag_fade_in(const juce::MouseEvent& event)
{
	const auto* model_clip = context.project.find_clip(current->anchor);
	const auto new_fade_in = layout.viewport.x_to_beat(event.x) * samples_per_beat(context.project.tempo, layout.sample_rate()) - model_clip->start;

	context.clips.set_fade_in(current->anchor, (std::int64_t) new_fade_in);
}

void TimelineMouse::drag_fade_out(const juce::MouseEvent& event)
{
	const auto* model_clip = context.project.find_clip(current->anchor);
	const auto new_fade_out = model_clip->start + model_clip->length - layout.viewport.x_to_beat(event.x) * samples_per_beat(context.project.tempo, layout.sample_rate());

	context.clips.set_fade_out(current->anchor, (std::int64_t) new_fade_out);
}

void TimelineMouse::drag_trim_left(const juce::MouseEvent& event)
{
	const auto* model_clip = context.project.find_clip(current->anchor);

	if (model_clip == nullptr) {
		const auto tick = layout.tick_at(event.x, event.mods);
		context.patterns.set_clip_start(current->anchor, tick);
		context.clips.set_midi_start(current->anchor, tick);
		return;
	}

	const auto new_trim_left = layout.snap(layout.viewport.x_to_beat(event.x), event.mods) * samples_per_beat(context.project.tempo, layout.sample_rate()) - model_clip->start;

	context.clips.set_trim_left(current->anchor, (std::int64_t) new_trim_left);
}

void TimelineMouse::drag_trim_right(const juce::MouseEvent& event)
{
	const auto* model_clip = context.project.find_clip(current->anchor);

	if (model_clip == nullptr) {
		const auto tick = layout.tick_at(event.x, event.mods);
		context.patterns.set_clip_end(current->anchor, tick);
		context.clips.set_midi_end(current->anchor, tick);
		return;
	}

	const auto new_trim_right = model_clip->start + model_clip->length - layout.snap(layout.viewport.x_to_beat(event.x), event.mods) * samples_per_beat(context.project.tempo, layout.sample_rate());

	context.clips.set_trim_right(current->anchor, (std::int64_t) new_trim_right);
}

void TimelineMouse::up(const juce::MouseEvent& event)
{
	if (comp) {
		finish_comp(event);
		return;
	}

	if (time_selection) {
		if (time_selection->selected)
			context.locate_to_tick(context.project.loop.start);

		time_selection.reset();
		return;
	}

	if (!current)
		return;

	if (!event.mouseWasDraggedSinceMouseDown())
		context.selection.select_only(current->anchor);
	else if (current->zone == ClipZone::body)
		context.clips.move_selected(current->move, context.engine.sample_rate.load());

	current.reset();
}
