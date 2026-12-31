#include "ui/drum_rack/step_row.h"

#include "core/audio/drum_events.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float WIDEST_GAP = 1.0f;
	constexpr float GAP_SHARE = 0.1f;
	constexpr float VERTICAL_MARGIN = 3.0f;
	constexpr float CORNER_RADIUS = 2.0f;
	constexpr float UNFILLED_ALPHA = 0.3f;
	constexpr float VALUE_WIDTH = 40.0f;
	constexpr float VALUE_FONT_SIZE = 12.0f;
	constexpr float PERCENT = 100.0f;
	constexpr float SELECTED_BORDER = 1.5f;
	constexpr float DOT_SIZE = 4.0f;
	constexpr float PLAYING_BRIGHTNESS = 0.4f;
	constexpr float OTHER_BEAT_BRIGHTNESS = 0.15f;
	constexpr float VELOCITY_PER_PIXEL = 0.01f;
	constexpr float OFFSET_PER_PIXEL = 0.01f;
	constexpr int PIXELS_PER_REPEAT = 12;
	constexpr int DRAG_THRESHOLD = 4;

	float offset_share(const Note& note)
	{
		return (float) note.offset / (float) std::max<std::int64_t>(1, note.length);
	}

	juce::String percent_text(float share)
	{
		return juce::String(juce::roundToInt(share * PERCENT)) + " %";
	}

	bool is_changed(const Note& note)
	{
		return !juce::exactlyEqual(note.pan, 0.0f) || !juce::exactlyEqual(note.tune, 0.0f) || !juce::exactlyEqual(note.decay, 0.0f);
	}
}

StepRow::StepRow(AppContext& context) : context(context)
{
}

void StepRow::show(const Pattern* shown, const Track& sound, StepMode shown_mode)
{
	pattern = shown != nullptr ? shown->id : PatternId{};
	length = shown != nullptr ? shown->length : 0;
	swing = shown != nullptr ? shown->swing : Pattern::NO_SWING;
	pitch = sound.sample.pitch;
	cells = shown != nullptr ? step_cells(*shown, pitch, context.project.tempo.signature) : std::vector<StepCell>{};
	mode = shown_mode;
	colour = juce::Colour(sound.colour);
	repaint();
}

void StepRow::show_playing(std::optional<std::int64_t> position)
{
	std::optional<StepCell> cell;

	if (position)
		for (const auto& candidate : cells)
			if (swung_position(candidate.start, swing) <= *position)
				cell = candidate;

	if (playing == cell)
		return;

	playing = cell;
	repaint();
}

const Pattern* StepRow::find_pattern() const
{
	return std::as_const(context.project).find_pattern(pattern);
}

const StepCell& StepRow::cell_of(std::int64_t position) const
{
	const auto after = std::ranges::upper_bound(cells, position, {}, &StepCell::start);
	return after == cells.begin() ? cells.front() : *std::prev(after);
}

std::int64_t StepRow::shown_length(const Note& note) const
{
	const auto& cell = cell_of(note.position);
	return note.repeats == 1 && cell.start == note.position ? cell.length : std::min(note.length, cell.length);
}

StepCell StepRow::shown_span(const Note& note) const
{
	const auto cell_length = shown_length(note);
	const auto shift = std::llround(offset_share(note) * (float) cell_length);
	return {note.position + std::max(0LL, shift), cell_length - std::abs(shift)};
}

juce::Rectangle<float> StepRow::area_of(std::int64_t start, std::int64_t ticks) const
{
	const auto pixels_per_tick = (float) getWidth() / (float) std::max<std::int64_t>(1, length);
	const auto width = (float) std::min(ticks, length - start) * pixels_per_tick;
	return juce::Rectangle<float>((float) start * pixels_per_tick, 0.0f, width, (float) getHeight()).reduced(std::min(WIDEST_GAP, width * GAP_SHARE), VERTICAL_MARGIN);
}

std::int64_t StepRow::tick_at(float x) const
{
	const auto tick = (std::int64_t) (x / (float) std::max(1, getWidth()) * (float) length);
	return std::clamp<std::int64_t>(tick, 0, std::max<std::int64_t>(0, length - 1));
}

const Note* StepRow::note_at(float x) const
{
	const auto* shown = find_pattern();

	if (shown == nullptr)
		return nullptr;

	const auto tick = tick_at(x);
	const Note* found = nullptr;

	for (const auto& note : shown->notes)
		if (note.pitch == pitch && note.position <= tick && tick < note.position + shown_length(note))
			found = &note;

	return found != nullptr ? found : find_note(context.project, step_at(cell_of(tick).start));
}

void StepRow::paint(juce::Graphics& graphics)
{
	const auto* shown = find_pattern();

	if (shown == nullptr || cells.empty())
		return;

	paint_cells(graphics);

	for (const auto& note : shown->notes)
		if (note.pitch == pitch && note.position < length)
			paint_note(graphics, note);

	if (gesture && gesture->kind != GestureKind::undecided && gesture->kind != GestureKind::paint)
		paint_value(graphics);
}

void StepRow::paint_cells(juce::Graphics& graphics) const
{
	for (const auto& cell : cells) {
		const auto empty = cell.start / TICKS_PER_BEAT % 2 == 0 ? theme::PANEL_BORDER : theme::PANEL_BORDER.brighter(OTHER_BEAT_BRIGHTNESS);
		graphics.setColour(playing == cell ? empty.brighter(PLAYING_BRIGHTNESS) : empty);
		graphics.fillRoundedRectangle(area_of(cell.start, cell.length), CORNER_RADIUS);
	}
}

void StepRow::paint_note(juce::Graphics& graphics, const Note& note) const
{
	const auto is_playing = playing && note.position >= playing->start && note.position < playing->end();
	const auto shown = colour.brighter(is_playing ? PLAYING_BRIGHTNESS : 0.0f);
	const auto span = shown_span(note);
	const auto area = area_of(span.start, span.length);

	for (int repeat = 0; repeat < note.repeats; ++repeat) {
		const auto start = span.length * repeat / note.repeats;
		const auto end = span.length * (repeat + 1) / note.repeats;
		const auto part = area_of(span.start + start, end - start);

		if (part.isEmpty())
			continue;

		graphics.setColour(theme::PANEL_BORDER.interpolatedWith(shown, UNFILLED_ALPHA));
		graphics.fillRoundedRectangle(part, CORNER_RADIUS);
		graphics.setColour(shown);
		graphics.fillRoundedRectangle(part.withTop(part.getBottom() - part.getHeight() * note.velocity_of(repeat)), CORNER_RADIUS);
	}

	graphics.setColour(theme::TEXT);

	if (is_changed(note))
		graphics.fillEllipse(juce::Rectangle<float>(DOT_SIZE, DOT_SIZE).withCentre(area.getCentre()));

	if (context.selection.contains(step_at(note.position)))
		graphics.drawRoundedRectangle(area, CORNER_RADIUS, SELECTED_BORDER);
}

void StepRow::paint_value(juce::Graphics& graphics) const
{
	const auto* note = find_note(context.project, gesture->step);

	if (note == nullptr)
		return;

	const auto span = shown_span(*note);
	const auto step = area_of(span.start, span.length);
	const auto area = step.withSizeKeepingCentre(std::max(VALUE_WIDTH, step.getWidth()), step.getHeight()).constrainedWithin(getLocalBounds().toFloat());

	if (step.getWidth() < VALUE_WIDTH) {
		graphics.setColour(theme::MENU_BACKGROUND);
		graphics.fillRoundedRectangle(area, CORNER_RADIUS);
	}

	const auto value = [&] {
		if (gesture->kind == GestureKind::repeat)
			return "x " + juce::String(note->repeats);

		if (gesture->kind == GestureKind::offset)
			return (note->offset > 0 ? "+" : "") + percent_text(offset_share(*note));

		return percent_text(gesture->repeat ? note->velocity_of(*gesture->repeat) : note->velocity);
	}();

	graphics.setColour(theme::TEXT);
	graphics.setFont(juce::FontOptions(VALUE_FONT_SIZE));
	graphics.drawText(value, area, juce::Justification::centred, false);
}

void StepRow::mouseDown(const juce::MouseEvent& event)
{
	gesture.reset();

	if (cells.empty() || event.mods.isPopupMenu())
		return;

	const auto cell = cell_of(tick_at((float) event.x));
	const auto* note = note_at((float) event.x);

	if (event.mods.isShiftDown()) {
		if (note != nullptr)
			context.selection.toggle(step_at(note->position));

		return;
	}

	const auto drags_selected = mode != StepMode::repeat && note != nullptr && context.selection.contains(step_at(note->position));

	if (!drags_selected)
		context.selection.clear_steps();

	context.steps.begin_stroke();

	if (note != nullptr) {
		gesture = Gesture{GestureKind::undecided, step_at(note->position), false, note->repeats, cell, {}, {}};
		hold_values(*note, (float) event.x);
	} else if (mode == StepMode::steps) {
		gesture = Gesture{GestureKind::paint, step_at(cell.start), true, 1, cell, {}, {}};
		context.steps.set_step(gesture->step, true, cell.length);
	}
}

float StepRow::value_of(const Note& note) const
{
	return mode == StepMode::offset ? offset_share(note) : note.velocity;
}

void StepRow::hold_values(const Note& note, float x)
{
	if (!context.selection.steps.empty()) {
		for (const auto& step : context.selection.steps)
			if (const auto* selected = find_note(context.project, step))
				gesture->held.push_back({step, value_of(*selected)});

		return;
	}

	auto value = value_of(note);

	if (mode == StepMode::steps && note.repeats > 1) {
		const auto span = shown_span(note);
		const auto repeat = (tick_at(x) - span.start) * note.repeats / std::max<std::int64_t>(1, span.length);
		gesture->repeat = (int) std::clamp<std::int64_t>(repeat, 0, note.repeats - 1);
		value = note.velocity_of(*gesture->repeat);
	}

	gesture->held.push_back({gesture->step, value});
}

void StepRow::change_velocities(float change)
{
	for (const auto& [step, velocity] : gesture->held)
		if (gesture->repeat)
			context.steps.set_repeat_velocity(step, *gesture->repeat, velocity + change);
		else
			context.steps.set_velocity(step, velocity + change);
}

void StepRow::change_offsets(float change)
{
	for (const auto& [step, share] : gesture->held)
		context.steps.set_offset(step, share + change);
}

void StepRow::choose_kind(const juce::MouseEvent& event)
{
	if (mode == StepMode::repeat)
		gesture->kind = GestureKind::repeat;
	else if (mode == StepMode::offset)
		gesture->kind = GestureKind::offset;
	else if (std::abs(event.getDistanceFromDragStartY()) > std::abs(event.getDistanceFromDragStartX()))
		gesture->kind = GestureKind::velocity;
	else {
		gesture->kind = GestureKind::paint;
		context.selection.clear_steps();
		context.steps.set_step(gesture->step, false);
	}
}

void StepRow::mouseDrag(const juce::MouseEvent& event)
{
	if (!gesture)
		return;

	if (gesture->kind == GestureKind::undecided) {
		if (event.getDistanceFromDragStart() < DRAG_THRESHOLD)
			return;

		choose_kind(event);
	}

	const auto cell = cell_of(tick_at((float) event.x));
	const auto distance = -event.getDistanceFromDragStartY();

	if (gesture->kind == GestureKind::paint)
		paint_cells_to(cell);
	else if (gesture->kind == GestureKind::repeat)
		change_repeats_to(cell, distance);
	else if (gesture->kind == GestureKind::offset)
		change_offsets((float) event.getDistanceFromDragStartX() * OFFSET_PER_PIXEL);
	else
		change_velocities((float) distance * VELOCITY_PER_PIXEL);
}

void StepRow::paint_cells_to(const StepCell& cell)
{
	const auto first = std::min(gesture->reached.start, cell.start);
	const auto end = std::max(gesture->reached.end(), cell.end());

	if (gesture->turns_on) {
		for (const auto& painted : cells)
			if (painted.start >= first && painted.start < end)
				context.steps.set_step(step_at(painted.start), true, painted.length);
	} else if (cell != gesture->reached) {
		context.steps.remove_steps(pattern, pitch, first, end);
	}

	gesture->reached = cell;
}

void StepRow::change_repeats_to(const StepCell& cell, int distance)
{
	const auto repeats = gesture->repeats + distance / PIXELS_PER_REPEAT;
	std::vector<Step> changed{gesture->step};

	if (cell != gesture->reached) {
		const auto first = std::min(gesture->reached.start, cell.start);
		const auto end = std::max(gesture->reached.end(), cell.end());

		for (const auto& note : find_pattern()->notes)
			if (note.pitch == pitch && note.position >= first && note.position < end)
				changed.push_back(step_at(note.position));

		if (find_note(context.project, step_at(cell.start)) != nullptr)
			gesture->step = step_at(cell.start);
	}

	for (const auto& step : changed)
		context.steps.set_repeats(step, repeats);

	gesture->reached = cell;
}

void StepRow::mouseUp(const juce::MouseEvent&)
{
	if (gesture && gesture->kind == GestureKind::undecided && mode == StepMode::steps) {
		context.selection.clear_steps();
		context.steps.set_step(gesture->step, false);
	}

	gesture.reset();
	repaint();
}
