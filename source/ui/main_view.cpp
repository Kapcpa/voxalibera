#include "ui/main_view.h"

#include "ui/theme.h"

#include <algorithm>

namespace
{
	constexpr int WIDTH = 1360;
	constexpr int HEIGHT = 880;
	constexpr int TRANSPORT_HEIGHT = 48;
	constexpr int MIXER_HEIGHT = 260;
	constexpr int PLUGIN_CHAIN_HEIGHT = 168;
	constexpr int DRUM_RACK_HEIGHT = 280;
	constexpr int MIN_PIANO_ROLL_HEIGHT = 200;
	constexpr int MIN_TRACK_AREA_HEIGHT = 92;
	constexpr int GAP = 2;
}

MainView::MainView(AppContext& context) : settings(context.settings), transport_bar(context), track_area(context), plugin_chain(context), drum_rack(context), piano_roll(context), mixer(context)
{
	addAndMakeVisible(transport_bar);
	addAndMakeVisible(track_area);
	addAndMakeVisible(mixer);
	addAndMakeVisible(plugin_chain);
	addChildComponent(drum_rack);
	addChildComponent(piano_roll);
	addChildComponent(piano_roll_edge);

	piano_roll_edge.panel_height = [this] { return piano_roll.getHeight(); };
	piano_roll_edge.on_resize = [this](int height) {
		settings.piano_roll_height = std::max(height, MIN_PIANO_ROLL_HEIGHT);
		resized();
	};
	piano_roll_edge.on_resized = [this] {
		settings.piano_roll_height = piano_roll.getHeight();
		settings.save();
	};

	track_area.on_show_plugins = mixer.on_show_plugins = [this](TrackId id) {
		if (on_show_plugins)
			on_show_plugins(id);
	};

	setSize(WIDTH, HEIGHT);
}

void MainView::update()
{
	transport_bar.update();
	track_area.update();
	mixer.update();
	plugin_chain.update();
	drum_rack.update();
	piano_roll.update();
}

void MainView::set_mixer_visible(bool visible)
{
	mixer.setVisible(visible);
	resized();
}

void MainView::show_only(juce::Component& panel, bool visible)
{
	if (visible)
		for (auto* other : std::initializer_list<juce::Component*>{&plugin_chain, &drum_rack, &piano_roll})
			other->setVisible(false);

	panel.setVisible(visible);
	piano_roll_edge.setVisible(piano_roll.isVisible());
	resized();
}

void MainView::set_plugin_chain_visible(bool visible)
{
	show_only(plugin_chain, visible);
}

void MainView::set_drum_rack_visible(bool visible)
{
	show_only(drum_rack, visible);
}

void MainView::set_piano_roll_visible(bool visible)
{
	show_only(piano_roll, visible);
}

void MainView::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::WINDOW_BACKGROUND);
}

void MainView::resized()
{
	auto area = getLocalBounds();

	transport_bar.setBounds(area.removeFromTop(TRANSPORT_HEIGHT));
	area.removeFromTop(GAP);

	if (mixer.isVisible()) {
		mixer.setBounds(area.removeFromBottom(MIXER_HEIGHT));
		area.removeFromBottom(GAP);
	}

	if (plugin_chain.isVisible()) {
		plugin_chain.setBounds(area.removeFromBottom(PLUGIN_CHAIN_HEIGHT));
		area.removeFromBottom(GAP);
	}

	if (drum_rack.isVisible()) {
		drum_rack.setBounds(area.removeFromBottom(DRUM_RACK_HEIGHT));
		area.removeFromBottom(GAP);
	}

	if (piano_roll.isVisible()) {
		const auto highest = std::max(MIN_PIANO_ROLL_HEIGHT, area.getHeight() - GAP - MIN_TRACK_AREA_HEIGHT);
		piano_roll.setBounds(area.removeFromBottom(std::clamp(settings.piano_roll_height, MIN_PIANO_ROLL_HEIGHT, highest)));
		piano_roll_edge.setBounds(piano_roll.getBounds().withHeight(PanelEdge::HEIGHT).translated(0, -PanelEdge::HEIGHT / 2));
		area.removeFromBottom(GAP);
	}

	track_area.setBounds(area);
}
