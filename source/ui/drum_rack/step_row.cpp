#include "ui/drum_rack/step_row.h"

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
	constexpr int PIXELS_PER_REPEAT = 12;
	constexpr int DRAG_THRESHOLD = 4;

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
	cell_length = shown != nullptr ? step_length(*shown, context.project.tempo.signature) : STEP_TICKS;
	pitch = sound.sample.pitch;
	mode = shown_mode;
	colour = juce::Colour(sound.colour);
	repaint();
}

void StepRow::show_playing(std::optional<std::int64_t> cell)
{
	if (playing == cell)
		return;

	playing = cell;
	repaint();
}

const Pattern* StepRow::find_pattern() const
{
	return std::as_const(context.project).find_pattern(pattern);
}

std::int64_t StepRow::shown_length(const Note& note) const
{
	return note.repeats > 1 ? note.length : std::min(note.length, cell_length);
}

juce::Rectangle<float> StepRow::area_of(std::int64_t start, std::int64_t ticks) const
{
	const auto pixels_per_tick = (float) getWidth() / (float) std::max<std::int64_t>(1, length);
	const auto width = (float) std::min(ticks, length - start) * pixels_per_tick;
	return juce::Rectangle<float>((float) start * pixels_per_tick, 0.0f, width, (float) getHeight()).reduced(std::min(WIDEST_GAP, width * GAP_SHARE), VERTICAL_MARGIN);
}

std::int64_t StepRow::cell_at(float x) const
{
	const auto tick = (std::int64_t) (x / (float) std::max(1, getWidth()) * (float) length);
	return std::clamp<std::int64_t>(tick, 0, length - 1) / cell_length * cell_length;
}

const Note* StepRow::note_at(float x) const
{
	const auto* shown = find_pattern();

	if (shown == nullptr)
		return nullptr;

	const auto tick = (std::int64_t) (x / (float) std::max(1, getWidth()) * (float) length);
	const Note* found = nullptr;

	for (const auto& note : shown->notes)
		if (note.pitch == pitch && note.position <= tick && tick < note.position + shown_length(note))
			found = &note;

	return found != nullptr ? found : find_note(context.project, step_at(cell_at(x)));
}

void StepRow::paint(juce::Graphics& graphics)
{
	const auto* shown = find_pattern();

	if (shown == nullptr || length <= 0)
		return;

	paint_cells(graphics);

	for (const auto& note : shown->notes)
		if (note.pitch == pitch && note.position < length)
			paint_note(graphics, note);

	if (gesture && (gesture->kind == GestureKind::velocity || gesture->kind == GestureKind::repeat))
		paint_value(graphics);
}

void StepRow::paint_cells(juce::Graphics& graphics) const
{
	for (std::int64_t cell = 0; cell < length; cell += cell_length) {
		const auto empty = cell / TICKS_PER_BEAT % 2 == 0 ? theme::PANEL_BORDER : theme::PANEL_BORDER.brighter(OTHER_BEAT_BRIGHTNESS);
		graphics.setColour(playing == cell ? empty.brighter(PLAYING_BRIGHTNESS) : empty);
		graphics.fillRoundedRectangle(area_of(cell, cell_length), CORNER_RADIUS);
	}
}

void StepRow::paint_note(juce::Graphics& graphics, const Note& note) const
{
	const auto is_playing = playing && note.position >= *playing && note.position < *playing + cell_length;
	const auto shown = colour.brighter(is_playing ? PLAYING_BRIGHTNESS : 0.0f);
	const auto area = area_of(note.position, shown_length(note));

	for (int repeat = 0; repeat < note.repeats; ++repeat) {
		const auto start = shown_length(note) * repeat / note.repeats;
		const auto end = shown_length(note) * (repeat + 1) / note.repeats;
		const auto part = area_of(note.position + start, end - start);

		if (part.isEmpty())
			continue;

		graphics.setColour(theme::PANEL_BORDER.interpolatedWith(shown, UNFILLED_ALPHA));
		graphics.fillRoundedRectangle(part, CORNER_RADIUS);
		graphics.setColour(shown);
		graphics.fillRoundedRectangle(part.withTop(part.getBottom() - part.getHeight() * note.velocity), CORNER_RADIUS);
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

	const auto step = area_of(note->position, shown_length(*note));
	const auto area = step.withSizeKeepingCentre(std::max(VALUE_WIDTH, step.getWidth()), step.getHeight()).constrainedWithin(getLocalBounds().toFloat());

	if (step.getWidth() < VALUE_WIDTH) {
		graphics.setColour(theme::MENU_BACKGROUND);
		graphics.fillRoundedRectangle(area, CORNER_RADIUS);
	}

	const auto value = gesture->kind == GestureKind::repeat ? "x " + juce::String(note->repeats) : juce::String(juce::roundToInt(note->velocity * PERCENT)) + " %";
	graphics.setColour(theme::TEXT);
	graphics.setFont(juce::FontOptions(VALUE_FONT_SIZE));
	graphics.drawText(value, area, juce::Justification::centred, false);
}

void StepRow::mouseDown(const juce::MouseEvent& event)
{
	gesture.reset();

	if (length <= 0 || event.mods.isPopupMenu())
		return;

	const auto cell = cell_at((float) event.x);
	const auto* note = note_at((float) event.x);

	if (event.mods.isShiftDown()) {
		if (note != nullptr)
			context.selection.toggle(step_at(note->position));

		return;
	}

	context.selection.clear_steps();
	context.steps.begin_stroke();

	if (note != nullptr) {
		gesture = Gesture{GestureKind::undecided, step_at(note->position), false, note->velocity, note->repeats, cell};
	} else if (mode == StepMode::steps) {
		gesture = Gesture{GestureKind::paint, step_at(cell), true, 0.0f, 1, cell};
		context.steps.set_step(gesture->step, true, cell_length);
	}
}

void StepRow::choose_kind(const juce::MouseEvent& event)
{
	if (mode == StepMode::velocity)
		gesture->kind = GestureKind::velocity;
	else if (mode == StepMode::repeat)
		gesture->kind = GestureKind::repeat;
	else if (std::abs(event.getDistanceFromDragStartY()) > std::abs(event.getDistanceFromDragStartX()))
		gesture->kind = GestureKind::velocity;
	else {
		gesture->kind = GestureKind::paint;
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

	const auto cell = cell_at((float) event.x);

	if (gesture->kind == GestureKind::paint)
		paint_cells_to(cell);
	else
		change_values_to(mode == StepMode::steps ? gesture->reached : cell, -event.getDistanceFromDragStartY());
}

void StepRow::paint_cells_to(std::int64_t cell)
{
	const auto [first, last] = std::minmax(gesture->reached, cell);

	if (gesture->turns_on)
		for (auto painted = first; painted <= last; painted += cell_length)
			context.steps.set_step(step_at(painted), true, cell_length);
	else if (cell != gesture->reached)
		context.steps.remove_steps(pattern, pitch, first, last + cell_length);

	gesture->reached = cell;
}

void StepRow::change_values_to(std::int64_t cell, int distance)
{
	const auto [first, last] = std::minmax(gesture->reached, cell);
	const auto velocity = gesture->velocity + (float) distance * VELOCITY_PER_PIXEL;
	const auto repeats = gesture->repeats + distance / PIXELS_PER_REPEAT;
	std::vector<Step> changed{gesture->step};

	if (cell != gesture->reached)
		for (const auto& note : find_pattern()->notes)
			if (note.pitch == pitch && note.position >= first && note.position < last + cell_length)
				changed.push_back(step_at(note.position));

	for (const auto& step : changed)
		if (gesture->kind == GestureKind::velocity)
			context.steps.set_velocity(step, velocity);
		else
			context.steps.set_repeats(step, repeats);

	if (cell != gesture->reached && find_note(context.project, step_at(cell)) != nullptr)
		gesture->step = step_at(cell);

	gesture->reached = cell;
}

void StepRow::mouseUp(const juce::MouseEvent&)
{
	if (gesture && gesture->kind == GestureKind::undecided && mode == StepMode::steps)
		context.steps.set_step(gesture->step, false);

	gesture.reset();
	repaint();
}
