#include "ui/routing/track_routes.h"

#include "core/media/project_folders.h"
#include "core/project/routing.h"
#include "ui/tracks/input_choices.h"

#include <algorithm>

namespace
{
	std::vector<TrackId> edited_tracks(const AppContext& context, TrackId shown)
	{
		return context.selection.contains(shown) ? context.selection.tracks : std::vector{shown};
	}

	bool plays_into(const Track& track, TrackId bus)
	{
		return track.output == bus || std::ranges::find(track.sends, bus, &Send::bus) != track.sends.end();
	}

	RouteEntry entry_for(const Track& source, const Track& target, const Track& neighbour)
	{
		RouteEntry entry;
		entry.source = source.id;
		entry.target = target.id;
		entry.neighbour = neighbour.id;
		entry.text = neighbour.name;
		entry.colour = juce::Colour(neighbour.colour);
		return entry;
	}

	RouteEntry send_entry(const Track& source, const Track& target, const Track& neighbour, const Send& send)
	{
		auto entry = entry_for(source, target, neighbour);
		entry.is_send = true;
		entry.can_disconnect = true;
		entry.level_db = send.level_db;
		entry.pre_fader = send.pre_fader;
		return entry;
	}

	void show(juce::PopupMenu& menu, juce::Component& target)
	{
		menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target).withMinimumWidth(target.getWidth()));
	}

	void show_midi_input_menu(AppContext& context, const Track& track, juce::Component& target)
	{
		juce::PopupMenu menu;

		for (const auto& input : midi_input_choices(context.midi, track.midi_input))
			menu.addItem(describe_midi_input(input), true, input == track.midi_input, [&context, id = track.id, input] { context.tracks.set_midi_input(id, input); });

		show(menu, target);
	}
}

std::vector<RouteEntry> routes_into(const Project& project, const Track& track)
{
	std::vector<RouteEntry> entries;

	if (project.find_rack_of(track.id) != nullptr) {
		RouteEntry sample;
		sample.text = media_display_name(track.sample.file);
		return {sample};
	}

	if (project.is_audio_track(track.id)) {
		RouteEntry input;
		input.can_choose = true;
		input.text = describe_input(track.input, track.channels) + juce::String::fromUTF8(" \xc2\xb7 ") + describe_channels(track.channels);
		return {input};
	}

	if (track.kind == TrackKind::instrument) {
		RouteEntry input;
		input.can_choose = true;
		input.text = describe_midi_input(track.midi_input);
		return {input};
	}

	for (const auto* source : project.chain_owners()) {
		if (source->id == MASTER_TRACK)
			continue;

		if (source->output == track.id) {
			auto entry = entry_for(*source, track, *source);
			entry.can_disconnect = project.is_bus(track.id);
			entries.push_back(entry);
		}

		for (const auto& send : source->sends)
			if (send.bus == track.id)
				entries.push_back(send_entry(*source, track, *source, send));
	}

	return entries;
}

std::vector<RouteEntry> routes_out_of(const Project& project, const Track& track)
{
	if (track.id == MASTER_TRACK) {
		RouteEntry device;
		device.text = "Audio device";
		return {device};
	}

	const auto& output = *project.find_track(track.output);
	auto entry = entry_for(track, output, output);
	entry.can_choose = project.find_rack_of(track.id) == nullptr;
	std::vector<RouteEntry> entries{entry};

	for (const auto& send : track.sends) {
		const auto& bus = *project.find_track(send.bus);
		entries.push_back(send_entry(track, bus, bus, send));
	}

	return entries;
}

void show_input_menu(AppContext& context, TrackId id, juce::Component& target)
{
	const auto* track = context.project.find_track(id);

	if (track == nullptr || context.recorder.is_recording())
		return;

	if (track->kind == TrackKind::instrument) {
		show_midi_input_menu(context, *track, target);
		return;
	}

	const auto change = [&context, id](TrackChannels channels, TrackInput input) {
		const auto* changed = context.project.find_track(id);

		if (changed != nullptr && !context.recorder.is_recording())
			context.tracks.change_settings(id, {changed->name, channels, input});
	};

	juce::PopupMenu menu;

	for (const auto& input : input_choices(context.engine.device_manager, track->channels, track->input))
		menu.addItem(describe_input(input, track->channels), true, input == track->input, [change, channels = track->channels, input] { change(channels, input); });

	menu.addSeparator();

	for (const auto channels : {TrackChannels::mono, TrackChannels::stereo})
		menu.addItem(describe_channels(channels), true, channels == track->channels, [change, channels, input = aligned_input(track->input, channels)] { change(channels, input); });

	show(menu, target);
}

void show_output_menu(AppContext& context, TrackId id, juce::Component& target)
{
	const auto* track = context.project.find_track(id);

	if (track == nullptr)
		return;

	const auto edited = edited_tracks(context, id);
	juce::PopupMenu menu;
	menu.addItem(context.project.master.name, true, track->output == MASTER_TRACK, [&context, edited] { context.routes.set_output(edited, MASTER_TRACK); });

	for (const auto& bus : context.project.buses)
		if (can_route(context.project, id, bus.id))
			menu.addItem(bus.name, true, track->output == bus.id, [&context, edited, bus_id = bus.id] { context.routes.set_output(edited, bus_id); });

	menu.addSeparator();
	menu.addItem(edited.size() > 1 ? "Group Into New Bus" : "New Bus", [&context, edited] { context.routes.set_output_to_new_bus(edited); });
	show(menu, target);
}

void show_add_send_menu(AppContext& context, TrackId id, juce::Component& target)
{
	const auto* track = context.project.find_track(id);

	if (track == nullptr)
		return;

	const auto edited = edited_tracks(context, id);
	juce::PopupMenu menu;

	for (const auto& bus : context.project.buses)
		if (can_route(context.project, id, bus.id) && !plays_into(*track, bus.id))
			menu.addItem(bus.name, [&context, edited, bus_id = bus.id] { context.routes.add_send(edited, bus_id); });

	if (menu.getNumItems() > 0)
		menu.addSeparator();

	menu.addItem("New Bus", [&context, edited] { context.routes.add_send_to_new_bus(edited); });
	show(menu, target);
}

void show_add_source_menu(AppContext& context, TrackId bus, juce::Component& target)
{
	juce::PopupMenu menu;

	for (const auto* source : std::as_const(context.project).chain_owners())
		if (source->id != MASTER_TRACK && !plays_into(*source, bus) && can_route(context.project, source->id, bus))
			menu.addItem(source->name, [&context, id = source->id, bus] { context.routes.add_send({id}, bus); });

	if (menu.getNumItems() == 0)
		menu.addItem("No more tracks", false, false, nullptr);

	show(menu, target);
}
