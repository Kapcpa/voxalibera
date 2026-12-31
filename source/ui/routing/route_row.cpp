#include "ui/routing/route_row.h"

#include "core/automation/parameter_automation.h"
#include "engine/playback/levels.h"
#include "ui/theme.h"

#include <cmath>

namespace
{
	constexpr int TEXT_MARGIN = 8;
	constexpr int DOT_SIZE = 8;
	constexpr int ACTION_WIDTH = 22;
	constexpr int LEVEL_WIDTH = 66;
	constexpr int DRAG_THRESHOLD = 3;
	constexpr float FONT_SIZE = 12.5f;
	constexpr float LEVEL_FONT_SIZE = 11.0f;
	constexpr float CORNER_RADIUS = 3.0f;
	constexpr float LEVEL_ALPHA = 0.35f;
	constexpr float ICON_HALF_SIZE = 3.5f;
	constexpr float ICON_THICKNESS = 1.5f;
	constexpr float MIN_LEVEL_DB = -60.0f;
	constexpr float MAX_LEVEL_DB = 6.0f;
	constexpr float LEVEL_SKEW_CENTRE_DB = -12.0f;

	juce::NormalisableRange<float> level_range()
	{
		juce::NormalisableRange<float> range(MIN_LEVEL_DB, MAX_LEVEL_DB);
		range.setSkewForCentre(LEVEL_SKEW_CENTRE_DB);
		return range;
	}

	juce::String describe_level(const RouteEntry& entry)
	{
		const auto level = entry.level_db <= SILENT_DB ? juce::String("-inf") : juce::String(entry.level_db, 1);
		return entry.pre_fader ? "pre " + level : level;
	}

	juce::Path cross_around(juce::Point<float> centre)
	{
		juce::Path cross;
		cross.startNewSubPath(centre.translated(-ICON_HALF_SIZE, -ICON_HALF_SIZE));
		cross.lineTo(centre.translated(ICON_HALF_SIZE, ICON_HALF_SIZE));
		cross.startNewSubPath(centre.translated(ICON_HALF_SIZE, -ICON_HALF_SIZE));
		cross.lineTo(centre.translated(-ICON_HALF_SIZE, ICON_HALF_SIZE));
		return cross;
	}

	juce::Path chevron_around(juce::Point<float> centre)
	{
		juce::Path chevron;
		chevron.startNewSubPath(centre.translated(-ICON_HALF_SIZE, -ICON_HALF_SIZE / 2));
		chevron.lineTo(centre.translated(0.0f, ICON_HALF_SIZE / 2));
		chevron.lineTo(centre.translated(ICON_HALF_SIZE, -ICON_HALF_SIZE / 2));
		return chevron;
	}
}

RouteRow::RouteRow(AppContext& context, const RouteEntry& entry) : context(context), shown(entry)
{
	setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void RouteRow::show(const RouteEntry& entry)
{
	shown = entry;
	repaint();
}

void RouteRow::follow_automation()
{
	const auto address = ParameterAddress::send_of(shown.source, shown.target);
	automated = shown.is_send && !automation_of(context.project, address).is_empty();

	if (!automated)
		return;

	const auto level_db = value_at_position(address.kind, context.position_now(address));

	if (juce::approximatelyEqual(level_db, shown.level_db))
		return;

	shown.level_db = level_db;
	repaint();
}

juce::Rectangle<int> RouteRow::action_area() const
{
	return shown.can_choose || shown.can_disconnect ? getLocalBounds().removeFromRight(ACTION_WIDTH) : juce::Rectangle<int>();
}

void RouteRow::paint(juce::Graphics& graphics)
{
	const auto bounds = getLocalBounds().toFloat();
	graphics.setColour(hovered ? theme::PANEL_BORDER : theme::WIDGET_BACKGROUND);
	graphics.fillRoundedRectangle(bounds, CORNER_RADIUS);

	if (shown.is_send) {
		graphics.setColour(shown.colour.withAlpha(LEVEL_ALPHA));
		graphics.fillRoundedRectangle(bounds.withWidth(bounds.getWidth() * level_range().convertTo0to1(shown.level_db)), CORNER_RADIUS);
	}

	auto area = getLocalBounds();
	const auto action = action_area().toFloat().getCentre();
	area.removeFromRight(action_area().getWidth());
	area.removeFromLeft(TEXT_MARGIN);

	if (shown.neighbour != TrackId{}) {
		graphics.setColour(shown.colour);
		graphics.fillEllipse(area.removeFromLeft(DOT_SIZE).withSizeKeepingCentre(DOT_SIZE, DOT_SIZE).toFloat());
		area.removeFromLeft(TEXT_MARGIN);
	}

	if (shown.is_send) {
		graphics.setColour(theme::TEXT);
		graphics.setFont(juce::FontOptions(LEVEL_FONT_SIZE));
		graphics.drawText(describe_level(shown), area.removeFromRight(LEVEL_WIDTH), juce::Justification::centredRight);
	}

	graphics.setColour(theme::TEXT);
	graphics.setFont(juce::FontOptions(FONT_SIZE));
	graphics.drawText(shown.text, area, juce::Justification::centredLeft);

	if (!shown.can_choose && !shows_disconnect())
		return;

	graphics.setColour(action_hovered ? theme::TEXT : theme::DIM_TEXT);
	graphics.strokePath(shown.can_choose ? chevron_around(action) : cross_around(action), juce::PathStrokeType(ICON_THICKNESS));
}

void RouteRow::mouseEnter(const juce::MouseEvent& event)
{
	hovered = true;
	mouseMove(event);
	repaint();
}

void RouteRow::mouseMove(const juce::MouseEvent& event)
{
	const auto over_action = action_area().contains(event.getPosition());

	if (over_action == action_hovered)
		return;

	action_hovered = over_action;
	repaint();
}

void RouteRow::mouseExit(const juce::MouseEvent&)
{
	hovered = false;
	action_hovered = false;
	repaint();
}

void RouteRow::mouseDown(const juce::MouseEvent& event)
{
	dragging = false;
	action_pressed = action_area().contains(event.getPosition());
	grabbed_position = level_range().convertTo0to1(shown.level_db);

	if (event.mods.isPopupMenu())
		show_menu();
}

void RouteRow::mouseDrag(const juce::MouseEvent& event)
{
	if (!shown.is_send || automated || action_pressed || event.mods.isPopupMenu())
		return;

	if (!dragging && std::abs(event.getDistanceFromDragStartX()) < DRAG_THRESHOLD)
		return;

	dragging = true;
	const auto position = std::clamp(grabbed_position + (double) event.getDistanceFromDragStartX() / getWidth(), 0.0, 1.0);
	shown.level_db = level_range().convertFrom0to1((float) position);
	context.routes.set_send_level(shown.source, shown.target, shown.level_db);
	repaint();
}

void RouteRow::mouseUp(const juce::MouseEvent& event)
{
	if (dragging || event.mods.isPopupMenu() || !getLocalBounds().contains(event.getPosition()))
		return;

	const auto choose = shown.can_choose && (action_pressed || shown.neighbour == TrackId{});

	if (choose && on_choose)
		on_choose(*this);
	else if (action_pressed)
		disconnect();
	else
		follow();
}

void RouteRow::follow()
{
	if (shown.neighbour == MASTER_TRACK)
		context.selection.select_master();
	else if (context.project.find_track(shown.neighbour) != nullptr)
		context.selection.select_only(shown.neighbour);
}

void RouteRow::disconnect()
{
	if (shown.is_send)
		context.routes.remove_send(shown.source, shown.target);
	else if (shown.can_disconnect)
		context.routes.set_output({shown.source}, MASTER_TRACK);
}

void RouteRow::show_menu()
{
	if (!shown.is_send)
		return;

	juce::PopupMenu menu;
	menu.addItem("Pre-fader", true, shown.pre_fader, [&routes = context.routes, entry = shown] { routes.toggle_send_pre_fader(entry.source, entry.target); });
	menu.addItem("Reset to 0 dB", [&routes = context.routes, entry = shown] { routes.set_send_level(entry.source, entry.target, 0.0f); });
	menu.addItem("Remove Send", [&routes = context.routes, entry = shown] { routes.remove_send(entry.source, entry.target); });
	menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
}
