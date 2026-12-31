#pragma once

#include "core/app_context.h"
#include "ui/plugins/plugin_slot.h"
#include "ui/routing/route_column.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class PluginChainRow : public juce::Component
{
public:
	explicit PluginChainRow(AppContext& context);

	void show(const Track& track);
	int preferred_width() const;

	void paint(juce::Graphics& graphics) override;
	void resized() override;
	void mouseMove(const juce::MouseEvent& event) override;
	void mouseExit(const juce::MouseEvent& event) override;
	void mouseDown(const juce::MouseEvent& event) override;

	std::function<void(size_t)> on_browse;
	std::function<void()> on_browse_instruments;
	std::function<void(PluginId)> on_open;

	void follow_automation();

private:
	size_t gap_count() const { return slots.size() + 1; }
	juce::Rectangle<int> node_band() const;
	juce::Rectangle<int> branch_band() const;
	juce::Rectangle<int> sources_area() const;
	juce::Rectangle<int> track_area() const;
	juce::Rectangle<int> instrument_area() const;
	juce::Rectangle<int> gap_area(size_t gap) const;
	juce::Rectangle<int> slot_area(size_t index) const;
	juce::Rectangle<int> targets_area() const;
	juce::Rectangle<float> plus_area(size_t gap) const;
	std::optional<size_t> gap_at(juce::Point<int> position) const;
	std::optional<size_t> index_of(PluginId id) const;

	void rebuild(const Track& track);
	void show_routes(const Track& track);
	void show_instrument(const Track& track);
	std::unique_ptr<PluginSlot> make_slot(const Plugin& plugin);
	void click_slot(PluginId id);
	void drag_slot(const juce::MouseEvent& event);
	void drop_slot(PluginId id, const juce::MouseEvent& event);
	void set_hovered(std::optional<size_t> gap);

	void paint_track(juce::Graphics& graphics) const;
	void paint_branches(juce::Graphics& graphics, const RouteColumn& column, juce::Point<float> trunk, float column_edge) const;
	static void paint_wire(juce::Graphics& graphics, juce::Rectangle<float> area, juce::Colour colour, bool with_arrow);
	void paint_gap(juce::Graphics& graphics, size_t gap) const;

	AppContext& context;
	TrackId track_id;
	bool has_sources = false;
	bool has_instrument = false;
	juce::String track_name;
	juce::Colour track_colour;
	RouteColumn sources;
	RouteColumn targets;
	juce::TextButton add_instrument_button{"+ Add instrument"};
	std::unique_ptr<PluginSlot> instrument_slot;
	std::vector<std::unique_ptr<PluginSlot>> slots;
	std::optional<size_t> hovered_gap;
	std::optional<size_t> drop_gap;
};
