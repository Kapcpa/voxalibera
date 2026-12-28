#include "ui/plugins/eq_graph.h"

#include "ui/theme.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
	constexpr float LOWEST_HERTZ = 20.0f;
	constexpr float HIGHEST_HERTZ = 20000.0f;
	constexpr float RANGE_DB = 21.0f;
	constexpr float CORNER_RADIUS = 6.0f;
	constexpr float NODE_RADIUS = 9.0f;
	constexpr float GRAB_RADIUS = 13.0f;
	constexpr float NODE_FONT_SIZE = 11.0f;
	constexpr float LABEL_FONT_SIZE = 10.0f;
	constexpr float HINT_FONT_SIZE = 13.0f;
	constexpr float CURVE_THICKNESS = 2.0f;
	constexpr float BAND_ALPHA = 0.18f;
	constexpr float CURVE_STEP = 2.0f;
	constexpr float WHEEL_OCTAVES = 1.5f;
	constexpr int LABEL_WIDTH = 32;
	constexpr int LABEL_HEIGHT = 14;
	constexpr auto HINT = "Double-click to add a band";
	constexpr std::pair<float, const char*> FREQUENCY_LINES[]{{50.0f, "50"}, {100.0f, "100"}, {200.0f, "200"}, {500.0f, "500"}, {1000.0f, "1k"}, {2000.0f, "2k"}, {5000.0f, "5k"}, {10000.0f, "10k"}};
	constexpr int LEVEL_LINES[]{-18, -12, -6, 0, 6, 12, 18};
}

EqGraph::EqGraph(ParametricEq& eq) : eq(eq)
{
	for (size_t band = 0; band < eq.bands().size() && !selected; ++band)
		if (eq.bands()[band].is_on())
			selected = band;
}

juce::Rectangle<float> EqGraph::plot() const
{
	return getLocalBounds().toFloat();
}

float EqGraph::x_of(float frequency) const
{
	return plot().getX() + plot().getWidth() * std::log(frequency / LOWEST_HERTZ) / std::log(HIGHEST_HERTZ / LOWEST_HERTZ);
}

float EqGraph::y_of(float level_db) const
{
	return plot().getCentreY() - level_db / RANGE_DB * plot().getHeight() / 2.0f;
}

float EqGraph::frequency_at(float x) const
{
	return LOWEST_HERTZ * std::pow(HIGHEST_HERTZ / LOWEST_HERTZ, (x - plot().getX()) / plot().getWidth());
}

float EqGraph::level_at(float y) const
{
	return (plot().getCentreY() - y) / (plot().getHeight() / 2.0f) * RANGE_DB;
}

juce::Point<float> EqGraph::node_of(size_t index) const
{
	const auto& band = eq.bands()[index];
	const auto level_db = band.has_gain() ? band.gain.value() : juce::Decibels::gainToDecibels(band.q.value());
	return plot().reduced(NODE_RADIUS).getConstrainedPoint({x_of(band.frequency.value()), y_of(level_db)});
}

std::optional<size_t> EqGraph::band_at(juce::Point<float> position) const
{
	std::optional<size_t> nearest;
	auto nearest_distance = GRAB_RADIUS;

	for (size_t band = 0; band < eq.bands().size(); ++band) {
		if (!eq.bands()[band].is_on())
			continue;

		if (const auto distance = node_of(band).getDistanceFrom(position); distance < nearest_distance) {
			nearest = band;
			nearest_distance = distance;
		}
	}

	return nearest;
}

void EqGraph::mouseDown(const juce::MouseEvent& event)
{
	const auto band = band_at(event.position);

	if (!band)
		return;

	selected = band;
	changed();

	if (event.mods.isPopupMenu()) {
		show_menu(*band);
		return;
	}

	dragged = band;
	grab_offset = node_of(*band) - event.position;
}

void EqGraph::mouseDrag(const juce::MouseEvent& event)
{
	if (dragged && event.mouseWasDraggedSinceMouseDown())
		move_band(*dragged, event.position + grab_offset);
}

void EqGraph::mouseUp(const juce::MouseEvent&)
{
	dragged.reset();
}

void EqGraph::mouseDoubleClick(const juce::MouseEvent& event)
{
	if (!event.mods.isLeftButtonDown())
		return;

	if (const auto band = band_at(event.position)) {
		remove_band(*band);
		return;
	}

	if (const auto added = eq.add_band(frequency_at(event.position.x), level_at(event.position.y))) {
		selected = added;
		changed();
	}
}

void EqGraph::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
	const auto hovered = band_at(event.position);
	const auto band = hovered ? hovered : selected;

	if (!band)
		return;

	selected = band;
	auto& q = eq.bands()[*band].q;
	eq.set_parameter(q, q.value() * std::exp2(wheel.deltaY * WHEEL_OCTAVES));
	changed();
}

void EqGraph::move_band(size_t index, juce::Point<float> position)
{
	const auto& band = eq.bands()[index];
	const auto level_db = level_at(position.y);
	eq.set_parameter(band.frequency, frequency_at(position.x));

	if (band.has_gain())
		eq.set_parameter(band.gain, level_db);
	else
		eq.set_parameter(band.q, juce::Decibels::decibelsToGain(level_db));

	changed();
}

void EqGraph::remove_band(size_t band)
{
	eq.set_shape(band, EqShape::off);
	dragged.reset();
	selected.reset();
	changed();
}

void EqGraph::show_menu(size_t band)
{
	juce::PopupMenu menu;
	const auto& shapes = eq.bands()[band].shape_choice.info.choices;
	const juce::Component::SafePointer<EqGraph> self(this);

	for (int shape = (int) EqShape::bell; shape < shapes.size(); ++shape)
		menu.addItem(shapes[shape], true, shape == (int) eq.bands()[band].shape(), [self, band, shape] {
			if (self == nullptr)
				return;

			self->eq.set_shape(band, (EqShape) shape);
			self->changed();
		});

	menu.addSeparator();
	menu.addItem("Remove Band", [self, band] {
		if (self != nullptr)
			self->remove_band(band);
	});

	menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition());
}

void EqGraph::changed()
{
	repaint();

	if (on_change != nullptr)
		on_change();
}

juce::Path EqGraph::curve(const std::function<float(float)>& response) const
{
	juce::Path path;
	const auto area = plot();

	path.startNewSubPath(area.getX(), y_of(response(LOWEST_HERTZ)));

	for (auto x = area.getX() + CURVE_STEP; x <= area.getRight(); x += CURVE_STEP)
		path.lineTo(x, y_of(response(frequency_at(x))));

	return path;
}

void EqGraph::paint(juce::Graphics& graphics)
{
	juce::Path outline;
	outline.addRoundedRectangle(plot(), CORNER_RADIUS);

	{
		const juce::Graphics::ScopedSaveState state(graphics);
		graphics.reduceClipRegion(outline);
		graphics.fillAll(theme::GROOVE);
		paint_grid(graphics);

		if (selected) {
			auto band_curve = curve([this](float frequency) { return eq.band_response_db(*selected, frequency); });
			band_curve.lineTo(plot().getRight(), y_of(0.0f));
			band_curve.lineTo(plot().getX(), y_of(0.0f));
			band_curve.closeSubPath();
			graphics.setColour(theme::ACCENT.withAlpha(BAND_ALPHA));
			graphics.fillPath(band_curve);
		}

		const auto total = curve([this](float frequency) {
			auto level_db = 0.0f;

			for (size_t band = 0; band < eq.bands().size(); ++band)
				level_db += eq.band_response_db(band, frequency);

			return level_db;
		});

		graphics.setColour(theme::ACCENT);
		graphics.strokePath(total, juce::PathStrokeType(CURVE_THICKNESS, juce::PathStrokeType::curved));
		paint_nodes(graphics);
	}

	graphics.setColour(theme::PANEL_BORDER);
	graphics.strokePath(outline, juce::PathStrokeType(1.0f));
}

void EqGraph::paint_grid(juce::Graphics& graphics) const
{
	const auto area = plot();
	graphics.setFont(juce::FontOptions(LABEL_FONT_SIZE));

	for (const auto& [frequency, label] : FREQUENCY_LINES) {
		const auto x = (int) x_of(frequency);
		graphics.setColour(theme::GRID_BEAT);
		graphics.drawVerticalLine(x, area.getY(), area.getBottom());
		graphics.setColour(theme::DIM_TEXT);
		graphics.drawText(label, x - LABEL_WIDTH / 2, (int) area.getBottom() - LABEL_HEIGHT, LABEL_WIDTH, LABEL_HEIGHT, juce::Justification::centred, false);
	}

	for (const auto level_db : LEVEL_LINES) {
		const auto y = (int) y_of((float) level_db);
		graphics.setColour(level_db == 0 ? theme::GRID_BAR : theme::GRID_BEAT);
		graphics.drawHorizontalLine(y, area.getX(), area.getRight());
		graphics.setColour(theme::DIM_TEXT);
		graphics.drawText((level_db > 0 ? "+" : "") + juce::String(level_db), (int) area.getX() + 4, y - LABEL_HEIGHT, LABEL_WIDTH, LABEL_HEIGHT, juce::Justification::centredLeft, false);
	}
}

void EqGraph::paint_nodes(juce::Graphics& graphics) const
{
	auto any_on = false;

	for (size_t band = 0; band < eq.bands().size(); ++band) {
		if (!eq.bands()[band].is_on())
			continue;

		any_on = true;
		const auto circle = juce::Rectangle<float>(2.0f * NODE_RADIUS, 2.0f * NODE_RADIUS).withCentre(node_of(band));
		graphics.setColour(band == selected ? theme::ACCENT : theme::WIDGET_BACKGROUND);
		graphics.fillEllipse(circle);
		graphics.setColour(band == selected ? theme::ACCENT_TEXT : theme::ACCENT);
		graphics.drawEllipse(circle, 1.0f);
		graphics.setColour(band == selected ? theme::ACCENT_TEXT : theme::TEXT);
		graphics.setFont(juce::FontOptions(NODE_FONT_SIZE, juce::Font::bold));
		graphics.drawText(juce::String(band + 1), circle, juce::Justification::centred, false);
	}

	if (any_on)
		return;

	graphics.setColour(theme::DIM_TEXT);
	graphics.setFont(juce::FontOptions(HINT_FONT_SIZE));
	graphics.drawText(HINT, plot().withTrimmedBottom(plot().getHeight() / 2.0f), juce::Justification::centred, false);
}
