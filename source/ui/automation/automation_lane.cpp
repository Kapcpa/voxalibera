#include "ui/automation/automation_lane.h"

#include "core/automation/automatable_parameters.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float MARGIN = 8.0f;
	constexpr float POINT_RADIUS = 3.5f;
	constexpr float HOVERED_RADIUS = 5.0f;
	constexpr float GRAB_RADIUS = 9.0f;
	constexpr float LINE_WIDTH = 1.5f;
	constexpr float DASHES[]{4.0f, 4.0f};
	constexpr float CURVE_STEP = 2.0f;
	constexpr float DETENT_PIXELS = 3.0f;
	constexpr float SIDEWAYS_THRESHOLD = 4.0f;
	constexpr float PIXELS_PER_FULL_BEND = 80.0f;
	constexpr float VALUE_FONT_SIZE = 11.0f;
	constexpr int VALUE_WIDTH = 120;
	constexpr int VALUE_HEIGHT = 14;
	constexpr int VALUE_GAP = 8;

	std::optional<float> detent_of(ParameterAddress::Kind kind)
	{
		return kind == ParameterAddress::Kind::effect ? std::nullopt : std::optional(position_of_value(kind, 0.0f));
	}

	juce::String new_gesture_key()
	{
		return "automation:" + juce::String(juce::Time::getHighResolutionTicks());
	}
}

AutomationLane::AutomationLane(AppContext& context, const TimelineViewport& viewport, const ParameterAddress& address) : context(context), layout{context, viewport}, address(address)
{
}

void AutomationLane::show(juce::Colour track_colour)
{
	colour = track_colour;
}

AutomationCurve AutomationLane::shown_curve() const
{
	return curve_of_positions(address.kind, automation_of(context.project, address));
}

float AutomationLane::y_of(float position) const
{
	return MARGIN + (1.0f - position) * ((float) getHeight() - 2.0f * MARGIN);
}

float AutomationLane::position_at(float y, const juce::ModifierKeys& modifiers) const
{
	if (const auto detent = detent_of(address.kind); detent && !modifiers.isCommandDown() && std::abs(y - y_of(*detent)) < DETENT_PIXELS)
		return *detent;

	return std::clamp(1.0f - (y - MARGIN) / ((float) getHeight() - 2.0f * MARGIN), 0.0f, 1.0f);
}

juce::Point<float> AutomationLane::place_of(const AutomationPoint& point) const
{
	return {layout.tick_to_x(point.position), y_of(point.value)};
}

std::optional<size_t> AutomationLane::point_at(juce::Point<float> place) const
{
	const auto curve = shown_curve();
	std::optional<size_t> nearest;
	auto nearest_distance = GRAB_RADIUS;

	for (size_t index = 0; index < curve.points.size(); ++index)
		if (const auto distance = place_of(curve.points[index]).getDistanceFrom(place); distance < nearest_distance) {
			nearest = index;
			nearest_distance = distance;
		}

	return nearest;
}

std::optional<size_t> AutomationLane::line_at(float x) const
{
	const auto curve = shown_curve();

	for (size_t index = 0; index + 1 < curve.points.size(); ++index)
		if (x >= place_of(curve.points[index]).x && x < place_of(curve.points[index + 1]).x)
			return index;

	return std::nullopt;
}

size_t AutomationLane::add_point(const juce::MouseEvent& event, const juce::String& gesture_key)
{
	const auto value = value_at_position(address.kind, position_at(event.position.y, event.mods));
	return context.automation.add_point(address, {layout.tick_at(event.x, event.mods), value, 0.0f}, gesture_key);
}

void AutomationLane::mouseDown(const juce::MouseEvent& event)
{
	const auto point = point_at(event.position);

	if (event.mods.isPopupMenu()) {
		show_menu(point);
		return;
	}

	const auto key = new_gesture_key();

	if (event.mods.isShiftDown()) {
		if (const auto line = line_at(event.position.x))
			gesture = Gesture{*line, true, false, shown_curve().points[*line], {}, key};

		return;
	}

	if (point && event.getNumberOfClicks() == 2 && !added_with_last_click) {
		context.automation.remove_point(address, *point);
		hovered.reset();
		return;
	}

	added_with_last_click = !point;
	hovered = point ? *point : add_point(event, key);
	const auto grabbed = shown_curve().points[*hovered];
	gesture = Gesture{*hovered, false, !point, grabbed, point ? place_of(grabbed) - event.position : juce::Point<float>(), key};
	repaint();
}

void AutomationLane::mouseDrag(const juce::MouseEvent& event)
{
	if (!gesture || !event.mouseWasDraggedSinceMouseDown())
		return;

	if (gesture->bends)
		drag_bend(event);
	else
		drag_point(event);

	repaint();
}

void AutomationLane::drag_point(const juce::MouseEvent& event)
{
	gesture->moved_sideways = gesture->moved_sideways || std::abs(event.getDistanceFromDragStartX()) >= SIDEWAYS_THRESHOLD;
	const auto place = event.position + gesture->grab_offset;
	const auto tick = gesture->moved_sideways ? layout.tick_at(juce::roundToInt(place.x), event.mods) : gesture->grabbed.position;
	context.automation.move_point(address, gesture->point, tick, value_at_position(address.kind, position_at(place.y, event.mods)), gesture->key);
}

void AutomationLane::drag_bend(const juce::MouseEvent& event)
{
	const auto curve = shown_curve();

	if (gesture->point + 1 >= curve.points.size())
		return;

	const auto rises = curve.points[gesture->point + 1].value > curve.points[gesture->point].value;
	const auto change = (float) event.getDistanceFromDragStartY() / PIXELS_PER_FULL_BEND;
	context.automation.set_bend(address, gesture->point, gesture->grabbed.bend + (rises ? change : -change), gesture->key);
}

void AutomationLane::mouseUp(const juce::MouseEvent& event)
{
	gesture.reset();
	mouseMove(event);
}

void AutomationLane::mouseMove(const juce::MouseEvent& event)
{
	const auto bends = event.mods.isShiftDown() && line_at(event.position.x);
	hovered = bends ? std::nullopt : point_at(event.position);
	setMouseCursor(bends ? juce::MouseCursor::UpDownResizeCursor : hovered ? juce::MouseCursor::PointingHandCursor
																		   : juce::MouseCursor::NormalCursor);
	repaint();
}

void AutomationLane::mouseExit(const juce::MouseEvent&)
{
	hovered.reset();
	repaint();
}

void AutomationLane::show_menu(std::optional<size_t> point)
{
	auto& automation = context.automation;
	const auto curve = automation_of(context.project, address);
	juce::PopupMenu menu;

	if (point) {
		menu.addItem("Delete Point", [&automation, target = address, index = *point] { automation.remove_point(target, index); });
		menu.addItem("Straighten Line After", !juce::exactlyEqual(curve.points[*point].bend, 0.0f), false, [&automation, target = address, index = *point] { automation.set_bend(target, index, 0.0f, {}); });
		menu.addSeparator();
	}

	menu.addItem("Clear Automation", !curve.is_empty(), false, [&automation, target = address] { automation.clear(target); });
	menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition());
}

juce::Path AutomationLane::line_through(const AutomationCurve& curve) const
{
	const auto width = (float) getWidth();
	const auto first = place_of(curve.points.front());
	juce::Path line;
	line.startNewSubPath(std::min(0.0f, first.x), first.y);
	line.lineTo(first);

	for (size_t index = 0; index + 1 < curve.points.size(); ++index) {
		const auto from = place_of(curve.points[index]);
		const auto to = place_of(curve.points[index + 1]);

		if (!juce::exactlyEqual(curve.points[index].bend, 0.0f))
			for (auto x = std::max(from.x, 0.0f) + CURVE_STEP; x < std::min(to.x, width); x += CURVE_STEP)
				line.lineTo(x, y_of(curve.value_at(std::llround(layout.viewport.x_to_beat(x) * TICKS_PER_BEAT))));

		line.lineTo(to);
	}

	const auto last = place_of(curve.points.back());
	line.lineTo(std::max(width, last.x), last.y);
	return line;
}

void AutomationLane::paint(juce::Graphics& graphics)
{
	const auto curve = shown_curve();

	if (curve.is_empty()) {
		const auto y = y_of(chosen_position(context.project, context.plugins, address));
		graphics.setColour(theme::DIM_TEXT);
		graphics.drawDashedLine({0.0f, y, (float) getWidth(), y}, DASHES, (int) std::size(DASHES));
		return;
	}

	graphics.setColour(colour);
	graphics.strokePath(line_through(curve), juce::PathStrokeType(LINE_WIDTH));
	paint_points(graphics, curve);

	if (hovered && *hovered < curve.points.size())
		paint_value(graphics, curve.points[*hovered]);
}

void AutomationLane::paint_points(juce::Graphics& graphics, const AutomationCurve& curve) const
{
	for (size_t index = 0; index < curve.points.size(); ++index) {
		const auto place = place_of(curve.points[index]);

		if (place.x < -HOVERED_RADIUS || place.x > (float) getWidth() + HOVERED_RADIUS)
			continue;

		const auto radius = hovered == index ? HOVERED_RADIUS : POINT_RADIUS;
		const auto circle = juce::Rectangle<float>(2.0f * radius, 2.0f * radius).withCentre(place);
		graphics.setColour(hovered == index ? theme::TEXT : theme::WINDOW_BACKGROUND);
		graphics.fillEllipse(circle);
		graphics.setColour(colour);
		graphics.drawEllipse(circle, LINE_WIDTH);
	}
}

void AutomationLane::paint_value(juce::Graphics& graphics, const AutomationPoint& point) const
{
	const auto place = place_of(point).toInt();
	const auto fits_right = place.x + VALUE_GAP + VALUE_WIDTH < getWidth();
	const auto x = fits_right ? place.x + VALUE_GAP : place.x - VALUE_GAP - VALUE_WIDTH;
	const auto y = std::clamp(place.y - VALUE_HEIGHT / 2, 0, getHeight() - VALUE_HEIGHT);

	graphics.setColour(theme::TEXT);
	graphics.setFont(juce::FontOptions(VALUE_FONT_SIZE));
	graphics.drawText(describe_position(context.plugins, address, point.value), x, y, VALUE_WIDTH, VALUE_HEIGHT, fits_right ? juce::Justification::centredLeft : juce::Justification::centredRight, true);
}
