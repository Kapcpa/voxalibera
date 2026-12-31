#include "ui/plugins/plugin_chain_row.h"

#include "ui/routing/track_routes.h"
#include "ui/theme.h"

namespace
{
	constexpr auto ADD_SOURCE_TEXT = "+ Add source";
	constexpr auto ADD_SEND_TEXT = "+ Add send";
	constexpr int PADDING = 12;
	constexpr int MAX_NODE_HEIGHT = 136;
	constexpr int MAX_SLOT_HEIGHT = 96;
	constexpr int INPUT_WIDTH = 140;
	constexpr int ROUTES_WIDTH = 200;
	constexpr int BRANCH_WIDTH = 48;
	constexpr int BRANCH_MARGIN = 2;
	constexpr int TRACK_WIDTH = 120;
	constexpr int STRIPE_WIDTH = 4;
	constexpr int NAME_MARGIN = 10;
	constexpr int NAME_LINES = 2;
	constexpr float NAME_FONT_SIZE = 13.0f;
	constexpr float CORNER_RADIUS = 4.0f;
	constexpr float BORDER_WIDTH = 1.0f;
	constexpr float SEND_WIRE_WIDTH = 1.5f;
	constexpr int SLOT_WIDTH = 130;
	constexpr int GAP_WIDTH = 44;
	constexpr int ADD_BUTTON_HEIGHT = 26;
	constexpr float WIRE_WIDTH = 2.0f;
	constexpr float ARROW_SIZE = 6.0f;
	constexpr float PLUS_RADIUS = 9.0f;
	constexpr float PLUS_ARM = 4.0f;
	constexpr float DROP_MARKER_WIDTH = 3.0f;
}

PluginChainRow::PluginChainRow(AppContext& context) : context(context), sources(context), targets(context)
{
	sources.on_choose = [this](juce::Component& target) { show_input_menu(this->context, track_id, target); };
	sources.on_add = [this](juce::Component& target) { show_add_source_menu(this->context, track_id, target); };
	targets.on_choose = [this](juce::Component& target) { show_output_menu(this->context, track_id, target); };
	targets.on_add = [this](juce::Component& target) { show_add_send_menu(this->context, track_id, target); };

	add_instrument_button.onClick = [this] { on_browse_instruments(); };
	addChildComponent(add_instrument_button);

	for (auto* column : {&sources, &targets}) {
		column->on_scroll = [this] { repaint(); };
		addAndMakeVisible(column);
	}
}

void PluginChainRow::show(const Track& track)
{
	const auto shown_instrument = instrument_slot != nullptr ? instrument_slot->id() : PluginId{};
	const auto same_instrument = shown_instrument == (track.instrument ? track.instrument->id : PluginId{});
	const auto same_plugins = track.id == track_id && same_instrument && track.plugins.size() == slots.size() && std::equal(track.plugins.begin(), track.plugins.end(), slots.begin(), [](const Plugin& plugin, const auto& slot) { return plugin.id == slot->id(); });

	if (!same_plugins) {
		rebuild(track);
		resized();
	}

	show_routes(track);

	if (instrument_slot != nullptr)
		instrument_slot->show(*track.instrument, context.selection.plugin == track.instrument->id, context.plugins.is_missing(track.instrument->id), false);

	for (size_t index = 0; index < slots.size(); ++index) {
		const auto& plugin = track.plugins[index];
		slots[index]->show(plugin, context.selection.plugin == plugin.id, context.plugins.is_missing(plugin.id), track.plugins_bypassed);
	}

	repaint();
}

void PluginChainRow::show_routes(const Track& track)
{
	const auto others = context.selection.contains(track.id) ? (int) context.selection.tracks.size() - 1 : 0;
	track_name = others > 0 ? track.name + " +" + juce::String(others) : track.name;
	track_colour = juce::Colour(track.colour);
	sources.show(routes_into(context.project, track), context.project.is_bus(track.id) ? ADD_SOURCE_TEXT : "");
	targets.show(routes_out_of(context.project, track), track.id == MASTER_TRACK ? "" : ADD_SEND_TEXT);
}

void PluginChainRow::rebuild(const Track& track)
{
	has_sources = track.id == MASTER_TRACK || context.project.is_bus(track.id) || track.kind == TrackKind::drum_rack;
	has_instrument = track.kind == TrackKind::instrument;
	track_id = track.id;
	slots.clear();
	show_instrument(track);
	hovered_gap.reset();
	drop_gap.reset();

	for (const auto& plugin : track.plugins) {
		auto slot = make_slot(plugin);
		const auto id = plugin.id;
		slot->on_drag = [this](const juce::MouseEvent& event) { drag_slot(event); };
		slot->on_drop = [this, id](const juce::MouseEvent& event) { drop_slot(id, event); };
		slots.push_back(std::move(slot));
	}
}

void PluginChainRow::show_instrument(const Track& track)
{
	instrument_slot = track.instrument ? make_slot(*track.instrument) : nullptr;
	add_instrument_button.setVisible(has_instrument && instrument_slot == nullptr);
}

std::unique_ptr<PluginSlot> PluginChainRow::make_slot(const Plugin& plugin)
{
	auto slot = std::make_unique<PluginSlot>(context, plugin);
	slot->on_click = [this, id = plugin.id] { click_slot(id); };
	addAndMakeVisible(*slot);
	return slot;
}

int PluginChainRow::preferred_width() const
{
	return targets_area().getRight() + PADDING;
}

juce::Rectangle<int> PluginChainRow::node_band() const
{
	const auto height = std::min(getHeight() - 2 * PADDING, MAX_NODE_HEIGHT);
	return {0, (getHeight() - height) / 2, getWidth(), height};
}

juce::Rectangle<int> PluginChainRow::branch_band() const
{
	return getLocalBounds().reduced(0, BRANCH_MARGIN);
}

juce::Rectangle<int> PluginChainRow::sources_area() const
{
	return branch_band().withX(PADDING).withWidth(has_instrument ? 0 : (has_sources ? ROUTES_WIDTH : INPUT_WIDTH));
}

juce::Rectangle<int> PluginChainRow::track_area() const
{
	return node_band().withX(sources_area().getRight() + BRANCH_WIDTH).withWidth(TRACK_WIDTH).withSizeKeepingCentre(TRACK_WIDTH, std::min(node_band().getHeight(), MAX_SLOT_HEIGHT));
}

juce::Rectangle<int> PluginChainRow::instrument_area() const
{
	return track_area().withX(track_area().getRight() + GAP_WIDTH).withWidth(SLOT_WIDTH);
}

juce::Rectangle<int> PluginChainRow::gap_area(size_t gap) const
{
	const auto chain_start = has_instrument ? instrument_area().getRight() : track_area().getRight();
	return node_band().withX(chain_start + (int) gap * (GAP_WIDTH + SLOT_WIDTH)).withWidth(GAP_WIDTH);
}

juce::Rectangle<int> PluginChainRow::slot_area(size_t index) const
{
	return node_band().withX(gap_area(index).getRight()).withWidth(SLOT_WIDTH).withSizeKeepingCentre(SLOT_WIDTH, std::min(node_band().getHeight(), MAX_SLOT_HEIGHT));
}

juce::Rectangle<int> PluginChainRow::targets_area() const
{
	return branch_band().withX(gap_area(slots.size()).getRight() + BRANCH_WIDTH).withWidth(ROUTES_WIDTH);
}

juce::Rectangle<float> PluginChainRow::plus_area(size_t gap) const
{
	return juce::Rectangle<float>(2 * PLUS_RADIUS, 2 * PLUS_RADIUS).withCentre(gap_area(gap).getCentre().toFloat());
}

std::optional<size_t> PluginChainRow::gap_at(juce::Point<int> position) const
{
	for (size_t gap = 0; gap < gap_count(); ++gap)
		if (gap_area(gap).withY(0).withHeight(getHeight()).contains(position))
			return gap;

	return std::nullopt;
}

std::optional<size_t> PluginChainRow::index_of(PluginId id) const
{
	for (size_t index = 0; index < slots.size(); ++index)
		if (slots[index]->id() == id)
			return index;

	return std::nullopt;
}

void PluginChainRow::resized()
{
	sources.setBounds(sources_area());
	targets.setBounds(targets_area());
	add_instrument_button.setBounds(instrument_area().withSizeKeepingCentre(SLOT_WIDTH, ADD_BUTTON_HEIGHT));

	if (instrument_slot != nullptr)
		instrument_slot->setBounds(instrument_area());

	for (size_t index = 0; index < slots.size(); ++index)
		slots[index]->setBounds(slot_area(index));
}

void PluginChainRow::paint(juce::Graphics& graphics)
{
	const auto centre = node_band().toFloat().getCentreY();
	paint_branches(graphics, sources, {(float) track_area().getX(), centre}, (float) sources_area().getRight());
	paint_branches(graphics, targets, {(float) gap_area(slots.size()).getRight(), centre}, (float) targets_area().getX());
	paint_track(graphics);

	if (has_instrument)
		paint_wire(graphics, node_band().withX(track_area().getRight()).withWidth(GAP_WIDTH).toFloat(), theme::DIM_TEXT, true);

	for (size_t gap = 0; gap < gap_count(); ++gap)
		paint_gap(graphics, gap);
}

void PluginChainRow::paint_track(juce::Graphics& graphics) const
{
	auto area = track_area();
	const auto bounds = area.toFloat();
	graphics.setColour(theme::PANEL_BACKGROUND);
	graphics.fillRoundedRectangle(bounds, CORNER_RADIUS);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawRoundedRectangle(bounds, CORNER_RADIUS, BORDER_WIDTH);
	graphics.setColour(track_colour);
	graphics.fillRect(area.removeFromLeft(STRIPE_WIDTH));
	graphics.setColour(theme::TEXT);
	graphics.setFont(juce::FontOptions(NAME_FONT_SIZE, juce::Font::bold));
	graphics.drawFittedText(track_name, area.reduced(NAME_MARGIN), juce::Justification::centredLeft, NAME_LINES);
}

void PluginChainRow::paint_branches(juce::Graphics& graphics, const RouteColumn& column, juce::Point<float> trunk, float column_edge) const
{
	const auto middle = (trunk.x + column_edge) / 2.0f;

	for (const auto& branch : column.visible_branches()) {
		const auto y = (float) column.getY() + branch.y;
		juce::Path wire;
		wire.startNewSubPath(trunk);
		wire.cubicTo(middle, trunk.y, middle, y, column_edge, y);
		graphics.setColour(branch.is_send ? branch.colour : theme::DIM_TEXT);
		graphics.strokePath(wire, juce::PathStrokeType(branch.is_send ? SEND_WIRE_WIDTH : WIRE_WIDTH));
	}
}

void PluginChainRow::paint_wire(juce::Graphics& graphics, juce::Rectangle<float> area, juce::Colour colour, bool with_arrow)
{
	const auto y = area.getCentreY();
	graphics.setColour(colour);
	graphics.drawLine(area.getX(), y, area.getRight() - (with_arrow ? ARROW_SIZE : 0.0f), y, WIRE_WIDTH);

	if (!with_arrow)
		return;

	juce::Path arrow;
	arrow.addTriangle(area.getRight() - ARROW_SIZE, y - ARROW_SIZE / 2, area.getRight() - ARROW_SIZE, y + ARROW_SIZE / 2, area.getRight(), y);
	graphics.fillPath(arrow);
}

void PluginChainRow::paint_gap(juce::Graphics& graphics, size_t gap) const
{
	const auto area = gap_area(gap).toFloat();
	const auto selected = context.selection.gap == gap;
	const auto hovered = hovered_gap == gap;
	const auto colour = selected ? theme::ACCENT : (hovered ? theme::TEXT : theme::DIM_TEXT);
	paint_wire(graphics, area, colour, gap < slots.size());

	if (drop_gap == gap) {
		graphics.setColour(theme::ACCENT);
		graphics.fillRect(juce::Rectangle<float>(DROP_MARKER_WIDTH, area.getHeight()).withCentre(area.getCentre()));
		return;
	}

	if (!selected && !hovered)
		return;

	const auto plus = plus_area(gap);
	graphics.setColour(selected ? theme::ACCENT : theme::WIDGET_BACKGROUND);
	graphics.fillEllipse(plus);
	graphics.setColour(selected ? theme::ACCENT_TEXT : theme::TEXT);
	graphics.drawLine(plus.getCentreX() - PLUS_ARM, plus.getCentreY(), plus.getCentreX() + PLUS_ARM, plus.getCentreY(), WIRE_WIDTH);
	graphics.drawLine(plus.getCentreX(), plus.getCentreY() - PLUS_ARM, plus.getCentreX(), plus.getCentreY() + PLUS_ARM, WIRE_WIDTH);
}

void PluginChainRow::set_hovered(std::optional<size_t> gap)
{
	if (gap == hovered_gap)
		return;

	hovered_gap = gap;
	repaint();
}

void PluginChainRow::mouseMove(const juce::MouseEvent& event)
{
	set_hovered(gap_at(event.getPosition()));
}

void PluginChainRow::mouseExit(const juce::MouseEvent&)
{
	set_hovered(std::nullopt);
}

void PluginChainRow::mouseDown(const juce::MouseEvent& event)
{
	const auto gap = gap_at(event.getPosition());

	if (!gap) {
		context.selection.clear_chain();
		return;
	}

	const auto on_plus = plus_area(*gap).contains(event.position);
	const auto already_selected = context.selection.gap == gap;
	context.selection.select_gap(*gap);

	if (on_plus || already_selected)
		on_browse(*gap);
}

void PluginChainRow::click_slot(PluginId id)
{
	if (context.selection.plugin == id) {
		on_open(id);
		return;
	}

	context.selection.select_only(id);
}

void PluginChainRow::drag_slot(const juce::MouseEvent& event)
{
	const auto gap = gap_at(event.getEventRelativeTo(this).getPosition());

	if (gap == drop_gap)
		return;

	drop_gap = gap;
	repaint();
}

void PluginChainRow::drop_slot(PluginId id, const juce::MouseEvent& event)
{
	const auto gap = gap_at(event.getEventRelativeTo(this).getPosition());
	const auto index = index_of(id);
	drop_gap.reset();
	repaint();

	if (!gap || !index)
		return;

	context.chains.move(id, track_id, *gap > *index ? *gap - 1 : *gap);
}

void PluginChainRow::follow_automation()
{
	sources.follow_automation();
	targets.follow_automation();
}
