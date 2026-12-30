#include "ui/mixer/mixer_view.h"

#include "ui/theme.h"

#include <algorithm>

namespace
{
	constexpr int BUS_GAP = 8;
}

MixerView::MixerView(AppContext& context) : context(context), master(context, MASTER_TRACK)
{
	connect(master);
	viewport.setViewedComponent(&strip_row, false);
	viewport.setScrollBarsShown(false, true);
	addAndMakeVisible(master);
	addAndMakeVisible(viewport);
}

void MixerView::connect(MixerStrip& strip)
{
	strip.on_show_plugins = [this](TrackId id) {
		if (on_show_plugins)
			on_show_plugins(id);
	};
	strip.on_show_automation = [this](TrackId id) {
		if (on_show_automation)
			on_show_automation(id);
	};
}

LevelMeter* MixerView::meter_for(TrackId id)
{
	const auto meter = context.publisher.meter_of(id);
	return meter == NO_METER ? nullptr : &context.engine.mixer.track_meters[(size_t) meter];
}

std::vector<const Track*> MixerView::shown_tracks() const
{
	std::vector<const Track*> shown;

	for (const auto& track : context.project.tracks) {
		shown.push_back(&track);

		if (track.shows_sounds)
			for (const auto& sound : track.sounds)
				shown.push_back(&sound);
	}

	for (const auto& bus : context.project.buses)
		shown.push_back(&bus);

	return shown;
}

void MixerView::update()
{
	if (context.project.revision != shown_project_revision || context.selection.revision != shown_selection_revision) {
		shown_project_revision = context.project.revision;
		shown_selection_revision = context.selection.revision;
		sync_strips();
		layout_strips();
	}

	master.update();

	for (auto& [id, strip] : strips)
		strip->update();
}

void MixerView::sync_strips()
{
	const auto shown_strips = shown_tracks();
	std::erase_if(strips, [&](const auto& entry) { return std::ranges::find(shown_strips, entry.first, &Track::id) == shown_strips.end(); });

	for (const auto* shown : shown_strips) {
		const auto& track = *shown;
		auto& strip = strips[track.id];

		if (strip == nullptr) {
			strip = std::make_unique<MixerStrip>(context, track.id);
			connect(*strip);
			strip_row.addAndMakeVisible(*strip);
		}

		const auto bus_colour = track.output == MASTER_TRACK ? std::nullopt : std::optional(juce::Colour(context.project.find_track(track.output)->colour));
		strip->show_track(track, bus_colour, context.selection.contains(track.id), meter_for(track.id));
	}

	master.show_master(context.project.master, context.project.master_volume_db, context.selection.master, &context.engine.mixer.master_meter);
}

void MixerView::layout_strips()
{
	const auto shown = shown_tracks();
	const auto track_count = shown.size() - context.project.buses.size();
	const auto left_of = [&](size_t position) { return (int) position * MixerStrip::WIDTH + (position >= track_count ? BUS_GAP : 0); };
	strip_row.setSize(left_of(shown.size()), viewport.getMaximumVisibleHeight());

	for (size_t position = 0; position < shown.size(); ++position)
		if (const auto strip = strips.find(shown[position]->id); strip != strips.end())
			strip->second->setBounds(left_of(position), 0, MixerStrip::WIDTH, strip_row.getHeight());
}

void MixerView::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::WINDOW_BACKGROUND);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawHorizontalLine(0, 0.0f, (float) getWidth());
}

void MixerView::resized()
{
	auto area = getLocalBounds().withTrimmedTop(1);
	master.setBounds(area.removeFromLeft(MixerStrip::WIDTH));
	viewport.setBounds(area);
	layout_strips();
}
