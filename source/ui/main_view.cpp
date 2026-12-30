#include "ui/main_view.h"

#include "ui/theme.h"

namespace
{
	constexpr int WIDTH = 1360;
	constexpr int HEIGHT = 880;
	constexpr int TRANSPORT_HEIGHT = 48;
	constexpr int MIXER_HEIGHT = 260;
	constexpr int PLUGIN_CHAIN_HEIGHT = 168;
	constexpr int DRUM_RACK_HEIGHT = 280;
	constexpr int GAP = 2;
}

MainView::MainView(AppContext& context) : transport_bar(context), track_area(context), plugin_chain(context), drum_rack(context), mixer(context)
{
	addAndMakeVisible(transport_bar);
	addAndMakeVisible(track_area);
	addAndMakeVisible(mixer);
	addAndMakeVisible(plugin_chain);
	addChildComponent(drum_rack);

	track_area.on_show_plugins = mixer.on_show_plugins = [this](TrackId id) {
		if (on_show_plugins)
			on_show_plugins(id);
	};

	mixer.on_show_automation = [this](TrackId id) { track_area.show_automation(id); };

	setSize(WIDTH, HEIGHT);
}

void MainView::update()
{
	transport_bar.update();
	track_area.update();
	mixer.update();
	plugin_chain.update();
	drum_rack.update();
}

void MainView::set_mixer_visible(bool visible)
{
	mixer.setVisible(visible);
	resized();
}

void MainView::set_plugin_chain_visible(bool visible)
{
	plugin_chain.setVisible(visible);

	if (visible)
		drum_rack.setVisible(false);

	resized();
}

void MainView::set_drum_rack_visible(bool visible)
{
	drum_rack.setVisible(visible);

	if (visible)
		plugin_chain.setVisible(false);

	resized();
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

	track_area.setBounds(area);
}
