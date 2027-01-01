#pragma once

#include "core/app_context.h"
#include "ui/drum_rack/drum_rack_view.h"
#include "ui/mixer/mixer_view.h"
#include "ui/piano_roll/piano_roll_view.h"
#include "ui/plugins/plugin_chain_view.h"
#include "ui/tracks/track_area_view.h"
#include "ui/transport_bar.h"
#include "ui/widgets/panel_edge.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

class MainView : public juce::Component
{
public:
	explicit MainView(AppContext& context);

	void update();

	bool is_mixer_visible() const { return mixer.isVisible(); }
	void set_mixer_visible(bool visible);

	bool is_plugin_chain_visible() const { return plugin_chain.isVisible(); }
	void set_plugin_chain_visible(bool visible);

	bool is_drum_rack_visible() const { return drum_rack.isVisible(); }
	void set_drum_rack_visible(bool visible);

	bool is_piano_roll_visible() const { return piano_roll.isVisible(); }
	void set_piano_roll_visible(bool visible);

	void paint(juce::Graphics& graphics) override;
	void resized() override;

	std::function<void(TrackId)> on_show_plugins;

private:
	void show_only(juce::Component& panel, bool visible);

	Settings& settings;
	TransportBar transport_bar;

public:
	TrackAreaView track_area;
	PluginChainView plugin_chain;
	DrumRackView drum_rack;
	PianoRollView piano_roll;

private:
	MixerView mixer;
	PanelEdge piano_roll_edge;
};
