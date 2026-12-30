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
		sync_fold_buttons();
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

void MixerView::sync_fold_buttons()
{
	std::erase_if(fold_buttons, [&](const auto& entry) {
		const auto* rack = context.project.find_track(entry.first);
		return rack == nullptr || rack->sounds.empty();
	});

	for (const auto& track : context.project.tracks) {
		if (track.sounds.empty())
			continue;

		auto& button = fold_buttons[track.id];

		if (button == nullptr) {
			button = std::make_unique<FoldButton>();
			button->onClick = [this, id = track.id] { context.tracks.toggle(id, &Track::shows_sounds, "Show Sounds"); };
			strip_row.addAndMakeVisible(*button);
		}

		button->show(track.shows_sounds);
	}
}

void MixerView::layout_strips()
{
	const auto height = viewport.getMaximumVisibleHeight();
	const auto& buses = context.project.buses;
	auto x = 0;

	for (const auto* track : shown_tracks()) {
		if (!buses.empty() && track->id == buses.front().id)
			x += BUS_GAP;

		if (const auto strip = strips.find(track->id); strip != strips.end())
			strip->second->setBounds(x, 0, MixerStrip::WIDTH, height);

		x += MixerStrip::WIDTH;

		if (const auto button = fold_buttons.find(track->id); button != fold_buttons.end()) {
			button->second->setBounds(x, 0, FoldButton::WIDTH, height);
			x += FoldButton::WIDTH;
		}
	}

	strip_row.setSize(x, height);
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
