#include "core/editing/route_editor.h"
#include "core/editing/track_editor.h"
#include "core/project/routing.h"
#include "core/saving/project_file.h"

#include <catch2/catch_test_macros.hpp>

namespace
{
	struct Song
	{
		Project project;
		EditHistory edits{project};
		Selection selection;
		TrackEditor tracks{project, edits, selection};
		RouteEditor routes{project, edits, selection};
		TrackId drums = tracks.add({"Drums", TrackChannels::stereo, {}});
		TrackId guitar = tracks.add({"Guitar", TrackChannels::mono, {}});
		TrackId group = routes.add_bus();
		TrackId reverb = routes.add_bus();
	};
}

TEST_CASE("buses can't be routed in a circle")
{
	Song song;
	song.routes.set_output({song.group}, song.reverb);
	song.routes.set_output({song.reverb}, song.group);
	song.routes.add_send({song.reverb}, song.group);
	song.routes.set_output({song.guitar}, song.drums);

	CHECK(song.project.find_track(song.group)->output == song.reverb);
	CHECK(song.project.find_track(song.reverb)->output == MASTER_TRACK);
	CHECK(song.project.find_track(song.reverb)->sends.empty());
	CHECK(song.project.find_track(song.guitar)->output == MASTER_TRACK);
	CHECK(buses_in_order(song.project).front()->id == song.group);
}

TEST_CASE("deleting a bus reconnects what fed it and undo brings the routes back")
{
	Song song;
	song.routes.set_output({song.drums}, song.group);
	song.routes.set_output({song.group}, song.reverb);
	song.routes.add_send({song.guitar}, song.group);
	song.selection.select_only(song.group);
	song.tracks.remove_selected();

	CHECK_FALSE(song.project.is_bus(song.group));
	CHECK(song.project.find_track(song.drums)->output == song.reverb);
	CHECK(song.project.find_track(song.guitar)->sends.empty());

	song.edits.undo();
	CHECK(song.project.buses.front().id == song.group);
	CHECK(song.project.find_track(song.drums)->output == song.group);
	CHECK(song.project.find_track(song.guitar)->sends.front().bus == song.group);
}

TEST_CASE("solo keeps the whole path of the soloed track and nothing else")
{
	Song song;
	song.routes.set_output({song.drums}, song.group);
	song.routes.add_send({song.guitar}, song.reverb);

	CHECK(SoloRouting(song.project).is_heard(song.guitar, MASTER_TRACK));

	song.tracks.toggle(song.drums, &Track::solo, "Solo");
	const SoloRouting track_solo(song.project);
	CHECK(track_solo.is_heard(song.drums, song.group));
	CHECK(track_solo.is_heard(song.group, MASTER_TRACK));
	CHECK_FALSE(track_solo.is_heard(song.guitar, MASTER_TRACK));
	CHECK_FALSE(track_solo.is_heard(song.guitar, song.reverb));

	song.edits.undo();
	song.tracks.toggle(song.reverb, &Track::solo, "Solo");
	const SoloRouting bus_solo(song.project);
	CHECK(bus_solo.is_heard(song.guitar, song.reverb));
	CHECK(bus_solo.is_heard(song.reverb, MASTER_TRACK));
	CHECK_FALSE(bus_solo.is_heard(song.guitar, MASTER_TRACK));
	CHECK_FALSE(bus_solo.is_heard(song.drums, song.group));
}

TEST_CASE("a track is early enough for its slowest path to the master")
{
	Song song;
	song.routes.set_output({song.group}, song.reverb);
	song.routes.add_send({song.guitar}, song.group);

	const RouteLatencies latencies(song.project, [&](const Track& bus) { return bus.id == song.group ? 10 : 100; });
	CHECK(latencies.after(*song.project.find_track(song.guitar)) == 110);
	CHECK(latencies.after(*song.project.find_track(song.drums)) == 0);
	CHECK(latencies.through(song.reverb) == 100);
}

TEST_CASE("buses and sends survive saving, broken routes fall back to the master")
{
	Song song;
	song.routes.set_output({song.drums}, song.group);
	song.routes.add_send({song.guitar}, song.reverb);
	song.routes.set_send_level(song.guitar, song.reverb, -7.5f);
	song.routes.toggle_send_pre_fader(song.guitar, song.reverb);

	const auto loaded = read_project(write_project(song.project, "test"));
	REQUIRE(loaded);
	CHECK(loaded->problems.isEmpty());
	CHECK(loaded->project.buses.size() == 2);
	CHECK(loaded->project.find_track(song.drums)->output == song.group);
	CHECK(loaded->project.find_track(song.guitar)->sends == song.project.find_track(song.guitar)->sends);

	song.project.find_track(song.group)->output = song.reverb;
	song.project.find_track(song.reverb)->output = song.group;
	song.project.find_track(song.guitar)->output = TrackId{999};
	const auto repaired = read_project(write_project(song.project, "test"));
	REQUIRE(repaired);
	CHECK(repaired->problems.size() == 2);
	CHECK(repaired->project.find_track(song.guitar)->output == MASTER_TRACK);
	CHECK(buses_in_order(repaired->project).size() == 2);
}

TEST_CASE("grouping tracks keeps the bus they already shared")
{
	Song song;
	song.routes.set_output({song.drums, song.guitar}, song.group);
	song.routes.set_output_to_new_bus({song.drums, song.guitar});

	const auto inner = song.project.buses.back().id;
	CHECK(song.selection.contains(inner));
	CHECK(song.project.find_track(song.drums)->output == inner);
	CHECK(song.project.find_track(song.guitar)->output == inner);
	CHECK(song.project.find_track(inner)->output == song.group);

	song.edits.undo();
	CHECK(song.project.buses.size() == 2);
	CHECK(song.project.find_track(song.drums)->output == song.group);
}
