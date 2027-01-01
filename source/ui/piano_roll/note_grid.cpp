#include "ui/piano_roll/note_grid.h"

#include "core/project/note_slides.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr int OCTAVE = 12;
	constexpr float EDGE_GRAB = 6.0f;
	constexpr float EDGE_SHARE = 0.25f;
	constexpr int SIDEWAYS_THRESHOLD = 8;
	constexpr float CORNER_RADIUS = 2.0f;
	constexpr float SELECTED_BORDER = 1.5f;
	constexpr float SLIDE_BORDER = 1.0f;
	constexpr float SLIDE_LINE = 1.5f;
	constexpr float POINTED_LINE = 1.0f;
	constexpr float POINTED_LINE_ALPHA = 0.5f;
	constexpr float POINTED_BRIGHTNESS = 0.5f;
	constexpr float NOTE_MARGIN = 0.5f;
	constexpr float PLAYHEAD_WIDTH = 1.5f;
	constexpr float OUTSIDE_ALPHA = 0.7f;
}

NoteGrid::NoteGrid(AppContext& context, const NoteLayout& layout) : context(context), layout(layout), audition(context)
{
}

void NoteGrid::point_at(const std::vector<NoteId>& notes)
{
	pointed = notes;
	repaint();
}

void NoteGrid::paint(juce::Graphics& graphics)
{
	paint_rows(graphics);
	paint_grid(graphics);

	const auto* clip = layout.clip();
	const auto* track = layout.track();

	if (clip != nullptr && track != nullptr) {
		paint_notes(graphics, *clip, *track);
		paint_slides(graphics, *clip);
		paint_outside(graphics, *clip);
	}

	paint_playhead(graphics);

	if (band) {
		graphics.setColour(theme::DROP_TARGET);
		graphics.fillRect(band->area);
		graphics.setColour(theme::ACCENT);
		graphics.drawRect(band->area);
	}
}

void NoteGrid::paint_rows(juce::Graphics& graphics) const
{
	graphics.fillAll(theme::PANEL_BACKGROUND);

	const auto lowest = std::max(0, layout.pitch_at((float) getHeight()));
	const auto highest = std::min(Note::MAX_PITCH, layout.pitch_at(0.0f));

	for (int pitch = lowest; pitch <= highest; ++pitch) {
		const auto row = juce::Rectangle<float>(0.0f, layout.top_of(pitch), (float) getWidth(), (float) NoteLayout::ROW_HEIGHT);

		if (is_black_key(pitch)) {
			graphics.setColour(theme::WINDOW_BACKGROUND);
			graphics.fillRect(row);
		}

		if (pitch % OCTAVE == 0) {
			graphics.setColour(theme::GRID_BAR);
			graphics.fillRect(row.withTop(row.getBottom() - 1.0f));
		}
	}
}

void NoteGrid::paint_grid(juce::Graphics& graphics) const
{
	for (const auto& line : layout.time.visible_grid_lines(getWidth())) {
		graphics.setColour(line.is_bar ? theme::BUS_DIVIDER : theme::PANEL_BORDER);
		graphics.drawVerticalLine((int) std::round(layout.time.viewport.beat_to_x(line.beat)), 0.0f, (float) getHeight());
	}
}

void NoteGrid::paint_notes(juce::Graphics& graphics, const MidiClip& clip, const Track& track) const
{
	const auto visible = getLocalBounds().toFloat();

	for (const auto& note : clip.notes) {
		const auto area = layout.area_of(clip, note).reduced(NOTE_MARGIN);
		const auto is_pointed = std::ranges::find(pointed, note.id) != pointed.end();

		if (is_pointed) {
			graphics.setColour(theme::TEXT.withAlpha(POINTED_LINE_ALPHA));
			graphics.fillRect(juce::Rectangle<float>(area.getX(), area.getBottom(), POINTED_LINE, std::max(0.0f, visible.getBottom() - area.getBottom())));
		}

		if (!area.intersects(visible))
			continue;

		const auto colour = note.is_slide ? theme::WINDOW_BACKGROUND : note_colour(track, note.velocity);
		graphics.setColour(is_pointed ? colour.brighter(POINTED_BRIGHTNESS) : colour);
		graphics.fillRoundedRectangle(area, CORNER_RADIUS);

		if (note.is_slide) {
			graphics.setColour(juce::Colour(track.colour));
			graphics.drawRoundedRectangle(area, CORNER_RADIUS, SLIDE_BORDER);
		}

		if (context.selection.contains(ClipNoteId{clip.id, note.id})) {
			graphics.setColour(theme::TEXT);
			graphics.drawRoundedRectangle(area, CORNER_RADIUS, SELECTED_BORDER);
		}
	}
}

void NoteGrid::paint_slides(juce::Graphics& graphics, const MidiClip& clip) const
{
	const auto middle = [this](float pitch) { return layout.top_of(0) - pitch * (float) NoteLayout::ROW_HEIGHT + (float) NoteLayout::ROW_HEIGHT / 2.0f; };
	const auto to_x = [&](std::int64_t position) { return layout.time.tick_to_x(clip.start + position - clip.offset); };
	graphics.setColour(theme::TEXT);

	for (const auto& slide : note_slides(clip))
		graphics.drawLine(to_x(slide.start), middle((float) slide.note_pitch + slide.from), to_x(slide.end), middle((float) slide.note_pitch + slide.to), SLIDE_LINE);
}

void NoteGrid::paint_outside(juce::Graphics& graphics, const MidiClip& clip) const
{
	const auto area = getLocalBounds().toFloat();
	graphics.setColour(theme::TAKE_LANES.withAlpha(OUTSIDE_ALPHA));
	graphics.fillRect(area.withRight(std::clamp(layout.time.tick_to_x(clip.start), 0.0f, area.getRight())));
	graphics.fillRect(area.withLeft(std::clamp(layout.time.tick_to_x(clip.end()), 0.0f, area.getRight())));
}

void NoteGrid::paint_playhead(juce::Graphics& graphics) const
{
	const auto tick = samples_to_ticks(context.engine.transport.position(), context.project.tempo, context.engine.sample_rate.load());
	const auto x = layout.time.tick_to_x(tick);

	if (x < 0.0f || x > (float) getWidth())
		return;

	graphics.setColour(theme::ACCENT);
	graphics.fillRect(x, 0.0f, PLAYHEAD_WIDTH, (float) getHeight());
}

NoteGrid::Zone NoteGrid::zone_at(juce::Point<float> position, const MidiClip& clip, const Note& note) const
{
	const auto area = layout.area_of(clip, note);
	const auto grab = std::min(EDGE_GRAB, area.getWidth() * EDGE_SHARE);

	if (position.x > area.getRight() - grab)
		return Zone::end;

	return position.x < area.getX() + grab ? Zone::start : Zone::body;
}

void NoteGrid::play(int pitch, float velocity)
{
	if (const auto* track = layout.track(); track != nullptr && !context.engine.transport.is_playing())
		audition.press(track->id, pitch, velocity);
}

void NoteGrid::mouseDown(const juce::MouseEvent& event)
{
	gesture.reset();
	band.reset();

	const auto* clip = layout.clip();

	if (clip == nullptr || event.mods.isPopupMenu())
		return;

	if (!context.selection.contains(clip->id))
		context.selection.select_only(clip->id);

	const auto* note = layout.note_at(event.position);

	if (event.mods.isShiftDown()) {
		if (note != nullptr)
			context.selection.toggle(ClipNoteId{clip->id, note->id});
		else
			band = BandGesture{{event.position, event.position}, context.selection.notes};

		return;
	}

	if (note != nullptr && event.getNumberOfClicks() == 2 && !added_with_last_click) {
		context.notes.remove({clip->id, note->id});
		return;
	}

	added_with_last_click = note == nullptr;

	if (note != nullptr)
		grab_note(event, *clip, *note);
	else
		add_note(event, *clip);
}

void NoteGrid::add_note(const juce::MouseEvent& event, const MidiClip& clip)
{
	const auto under = layout.tick_under(event.position.x);

	if (under < (double) clip.start || under >= (double) clip.end()) {
		context.selection.clear_notes();
		return;
	}

	const auto start = std::max(clip.start, layout.cell_start_at(event.position.x, event.mods));
	const auto added = context.notes.add_note(clip.id, start, layout.time.grid_step(), layout.pitch_at(event.position.y));

	if (const auto* note = clip.find_note(added)) {
		gesture = NoteGesture{Zone::end, *note, start, under, true, true};
		play(note->pitch, note->velocity);
	}
}

void NoteGrid::grab_note(const juce::MouseEvent& event, const MidiClip& clip, const Note& note)
{
	const auto id = ClipNoteId{clip.id, note.id};

	if (!context.selection.contains(id))
		context.selection.select_notes({id});

	context.notes.begin_gesture();
	gesture = NoteGesture{zone_at(event.position, clip, note), note, clip.song_tick(note), layout.tick_under(event.position.x)};
	play(note.pitch, note.velocity);
}

void NoteGrid::mouseDrag(const juce::MouseEvent& event)
{
	if (!event.mouseWasDraggedSinceMouseDown())
		return;

	if (band)
		drag_band(event);
	else if (gesture && gesture->zone == Zone::body)
		drag_body(event);
	else if (gesture)
		drag_edge(event);
}

void NoteGrid::drag_band(const juce::MouseEvent& event)
{
	band->area = juce::Rectangle<float>(event.mouseDownPosition, event.position);
	auto selected = band->selected_before;

	for (const auto& note : layout.notes_in(band->area))
		if (std::ranges::find(selected, note) == selected.end())
			selected.push_back(note);

	context.selection.select_notes(std::move(selected));
}

void NoteGrid::drag_body(const juce::MouseEvent& event)
{
	gesture->moved_sideways = gesture->moved_sideways || std::abs(event.getDistanceFromDragStartX()) >= SIDEWAYS_THRESHOLD;

	const auto moved = layout.tick_under(event.position.x) - gesture->grab_tick;
	const auto ticks = gesture->moved_sideways ? layout.snapped((double) gesture->start + moved, event.mods) - gesture->start : 0;
	const auto semitones = layout.pitch_at(event.position.y) - layout.pitch_at(event.mouseDownPosition.y);
	context.notes.move_selected(ticks, semitones);

	if (const auto* clip = layout.clip())
		if (const auto* note = clip->find_note(gesture->grabbed.id))
			play(note->pitch, note->velocity);
}

void NoteGrid::drag_edge(const juce::MouseEvent& event)
{
	const auto moved = layout.tick_under(event.position.x) - gesture->grab_tick;

	if (gesture->zone == Zone::start) {
		context.notes.move_starts(layout.snapped((double) gesture->start + moved, event.mods) - gesture->start);
		return;
	}

	const auto end = gesture->start + gesture->grabbed.length;

	if (!gesture->added) {
		context.notes.move_ends(layout.snapped((double) end + moved, event.mods) - end);
		return;
	}

	const auto reached = event.mods.isCommandDown() ? std::llround(layout.tick_under(event.position.x)) : layout.cell_start_at(event.position.x, event.mods) + layout.time.grid_step();
	context.notes.move_ends(event.mods.isCommandDown() ? reached - end : std::max<std::int64_t>(0, reached - end));
}

void NoteGrid::mouseUp(const juce::MouseEvent& event)
{
	audition.release();

	if (gesture && !gesture->added && !event.mouseWasDraggedSinceMouseDown())
		context.selection.select_notes({{layout.clip_id, gesture->grabbed.id}});

	gesture.reset();
	band.reset();
	show_cursor(event.position);
	repaint();
}

void NoteGrid::mouseMove(const juce::MouseEvent& event)
{
	show_cursor(event.position);
}

void NoteGrid::show_cursor(juce::Point<float> position)
{
	const auto* clip = layout.clip();
	const auto* note = layout.note_at(position);
	const auto on_edge = clip != nullptr && note != nullptr && zone_at(position, *clip, *note) != Zone::body;
	setMouseCursor(on_edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}
