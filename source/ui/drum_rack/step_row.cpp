#include "ui/drum_rack/step_row.h"

#include "ui/theme.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float STEP_GAP = 1.0f;
	constexpr float VERTICAL_MARGIN = 3.0f;
	constexpr float CORNER_RADIUS = 2.0f;
	constexpr float QUIETEST_ALPHA = 0.25f;
	constexpr float SELECTED_BORDER = 1.5f;
	constexpr float DOT_SIZE = 4.0f;
	constexpr float PLAYING_BRIGHTNESS = 0.4f;
	constexpr float OTHER_BEAT_BRIGHTNESS = 0.15f;
	constexpr float VELOCITY_PER_PIXEL = 0.01f;
	constexpr int DRAG_THRESHOLD = 4;
	constexpr int QUARTER = 4;

	bool is_changed(const Note& note)
	{
		return !juce::exactlyEqual(note.pan, 0.0f) || !juce::exactlyEqual(note.tune, 0.0f) || !juce::exactlyEqual(note.decay, 0.0f);
	}
}

StepRow::StepRow(AppContext& context) : context(context)
{
}

void StepRow::show(const Pattern* shown, const Track& sound)
{
	pattern = shown != nullptr ? shown->id : PatternId{};
	length = shown != nullptr ? shown->length : 0;
	pitch = sound.sample.pitch;
	colour = juce::Colour(sound.colour);
	repaint();
}

void StepRow::show_playing(std::optional<std::int64_t> step)
{
	if (playing == step)
		return;

	playing = step;
	repaint();
}

int StepRow::step_count() const
{
	return (int) ((length + STEP_TICKS - 1) / STEP_TICKS);
}

juce::Rectangle<float> StepRow::step_area(std::int64_t position) const
{
	const auto width = (float) getWidth() / (float) std::max(1, step_count());
	return juce::Rectangle<float>((float) (position / STEP_TICKS) * width, 0.0f, width, (float) getHeight()).reduced(STEP_GAP, VERTICAL_MARGIN);
}

std::int64_t StepRow::position_at(float x) const
{
	const auto step = (int) std::floor(x / (float) std::max(1, getWidth()) * (float) step_count());
	return std::clamp(step, 0, std::max(0, step_count() - 1)) * STEP_TICKS;
}

void StepRow::paint(juce::Graphics& graphics)
{
	for (std::int64_t position = 0; position < length; position += STEP_TICKS)
		paint_step(graphics, position);
}

void StepRow::paint_step(juce::Graphics& graphics, std::int64_t position) const
{
	const auto area = step_area(position);
	const auto* note = find_note(context.project, step_at(position));
	const auto beat = position * context.project.tempo.signature.beat_unit / (TICKS_PER_BEAT * QUARTER);
	const auto empty = beat % 2 == 0 ? theme::PANEL_BORDER : theme::PANEL_BORDER.brighter(OTHER_BEAT_BRIGHTNESS);
	auto fill = note != nullptr ? empty.interpolatedWith(colour, QUIETEST_ALPHA + (1.0f - QUIETEST_ALPHA) * note->velocity) : empty;

	if (playing == position)
		fill = fill.brighter(PLAYING_BRIGHTNESS);

	graphics.setColour(fill);
	graphics.fillRoundedRectangle(area, CORNER_RADIUS);

	if (note == nullptr)
		return;

	if (is_changed(*note)) {
		graphics.setColour(theme::TEXT);
		graphics.fillEllipse(juce::Rectangle<float>(DOT_SIZE, DOT_SIZE).withCentre(area.getCentre()));
	}

	if (context.selection.contains(step_at(position))) {
		graphics.setColour(theme::TEXT);
		graphics.drawRoundedRectangle(area, CORNER_RADIUS, SELECTED_BORDER);
	}
}

void StepRow::mouseDown(const juce::MouseEvent& event)
{
	gesture.reset();

	if (length <= 0 || event.mods.isPopupMenu())
		return;

	const auto step = step_at(position_at((float) event.x));
	const auto* note = find_note(context.project, step);

	if (event.mods.isShiftDown()) {
		if (note != nullptr)
			context.selection.toggle(step);

		return;
	}

	context.selection.clear_steps();
	context.steps.begin_stroke();
	gesture = Gesture{GestureKind::undecided, step, note != nullptr, note != nullptr ? note->velocity : 0.0f, step.position};

	if (note == nullptr) {
		gesture->kind = GestureKind::paint;
		context.steps.set_step(step, true);
	}
}

void StepRow::mouseDrag(const juce::MouseEvent& event)
{
	if (!gesture)
		return;

	if (gesture->kind == GestureKind::undecided) {
		if (event.getDistanceFromDragStart() < DRAG_THRESHOLD)
			return;

		const auto is_vertical = std::abs(event.getDistanceFromDragStartY()) > std::abs(event.getDistanceFromDragStartX());
		gesture->kind = is_vertical ? GestureKind::velocity : GestureKind::paint;

		if (!is_vertical)
			context.steps.set_step(gesture->step, false);
	}

	if (gesture->kind == GestureKind::velocity)
		context.steps.set_velocity(gesture->step, gesture->velocity - (float) event.getDistanceFromDragStartY() * VELOCITY_PER_PIXEL);
	else
		paint_steps_to(position_at((float) event.x));
}

void StepRow::paint_steps_to(std::int64_t position)
{
	const auto [first, last] = std::minmax(gesture->painted_to, position);

	for (auto painted = first; painted <= last; painted += STEP_TICKS)
		context.steps.set_step(step_at(painted), !gesture->was_on);

	gesture->painted_to = position;
}

void StepRow::mouseUp(const juce::MouseEvent&)
{
	if (gesture && gesture->kind == GestureKind::undecided)
		context.steps.set_step(gesture->step, false);

	gesture.reset();
}
