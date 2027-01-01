#include "core/drum_rack/drum_rack_editor.h"
#include "core/drum_rack/kit_panning.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace
{
	constexpr double RATE = 48000.0;

	SoundCharacter character_of_sines(double low, double high, float high_level)
	{
		juce::AudioBuffer<float> audio(1, 9600);

		for (int index = 0; index < audio.getNumSamples(); ++index)
			audio.setSample(0, index, (float) std::sin(juce::MathConstants<double>::twoPi * low * index / RATE) + high_level * (float) std::sin(juce::MathConstants<double>::twoPi * high * index / RATE));

		return character_of(SampleData(audio, RATE));
	}
}

TEST_CASE("kit pieces are recognised by whole words in names")
{
	CHECK(kit_piece_of("Kick Soft") == KitPiece::middle);
	CHECK(kit_piece_of("BD_01") == KitPiece::middle);
	CHECK(kit_piece_of("SnareTight2") == KitPiece::middle);
	CHECK(kit_piece_of("808-ClosedHat") == KitPiece::hat);
	CHECK(kit_piece_of("HIHAT open") == KitPiece::hat);
	CHECK(kit_piece_of("Floor Tom") == KitPiece::tom);
	CHECK(kit_piece_of("Ride Cymbal") == KitPiece::ride);
	CHECK(kit_piece_of("crash16") == KitPiece::crash);
	CHECK(kit_piece_of("SideStick-Hard") == KitPiece::middle);
	CHECK(kit_piece_of("Bass Drum") == KitPiece::middle);
	CHECK(kit_piece_of("Bell-Med") == KitPiece::ride);
	CHECK(kit_piece_of("Cowbell") == KitPiece::unknown);
	CHECK(kit_piece_of("Custom") == KitPiece::unknown);
	CHECK(kit_piece_of("That Pride") == KitPiece::unknown);
	CHECK(kit_piece_of("sample_03") == KitPiece::unknown);
	CHECK(kit_piece_of("") == KitPiece::unknown);
}

TEST_CASE("pitch is the tone of a drum and brightness the whole sound")
{
	const auto soft = character_of_sines(100.0, 5000.0, 0.0f);
	const auto hard = character_of_sines(100.0, 5000.0, 2.0f);
	CHECK(soft.pitch == Catch::Approx(100.0).epsilon(0.05));
	CHECK(soft.brightness == Catch::Approx(100.0).epsilon(0.1));
	CHECK(hard.pitch == Catch::Approx(100.0).epsilon(0.05));
	CHECK(hard.brightness > 3000.0);
}

TEST_CASE("a kit is spread like it stands around the drummer")
{
	const std::vector<KitSound> kit{{KitPiece::middle, {80.0, 60.0}}, {KitPiece::hat, {9000.0, 0.0}}, {KitPiece::tom, {300.0, 90.0}}, {KitPiece::tom, {200.0, 200.0}}, {KitPiece::tom, {140.0, 140.0}}, {KitPiece::crash, {3000.0, 0.0}}, {KitPiece::ride, {5000.0, 0.0}}, {KitPiece::crash, {6000.0, 0.0}}};
	const auto pans = kit_pans(kit);

	CHECK(pans[0] == Catch::Approx(0.0f));
	CHECK(pans[1] < 0.0f);
	CHECK(pans[3] < pans[4]);
	CHECK(pans[4] < pans[2]);
	CHECK(pans[5] < 0.0f);
	CHECK(pans[6] > 0.0f);
	CHECK(pans[7] > 0.0f);
}

TEST_CASE("unknown sounds stay in the center when low and spread to both sides when high")
{
	const auto pans = kit_pans({{KitPiece::unknown, {60.0, 0.0}}, {KitPiece::unknown, {9000.0, 0.0}}, {KitPiece::unknown, {7000.0, 0.0}}, {KitPiece::unknown, {0.0, 0.0}}});
	CHECK(pans[0] == Catch::Approx(0.0f));
	CHECK(pans[1] == Catch::Approx(0.7f));
	CHECK(pans[2] < -0.5f);
	CHECK(pans[3] == Catch::Approx(0.0f));
}

TEST_CASE("panning a kit is one undo step")
{
	Project project;
	EditHistory edits{project};
	Selection selection;
	TrackEditor tracks{project, edits, selection};
	DrumRackEditor drums{project, edits, tracks};
	const auto rack = drums.add_rack("Drums", 0);
	auto edit = edits.begin("Add Sounds");
	const auto kick = drums.add_sound(edit, rack, "Kick", "audio/missing.wav");
	const auto hat = drums.add_sound(edit, rack, "Hat", "audio/missing.wav");
	const auto renamed = drums.add_sound(edit, rack, "Tss", "audio/Open Hat.wav");
	edit.commit();
	tracks.set_pan(kick, 0.7f);

	drums.pan_kit(rack);
	CHECK(project.find_track(kick)->pan == Catch::Approx(0.0f));
	CHECK(project.find_track(hat)->pan == Catch::Approx(-0.6f));
	CHECK(project.find_track(renamed)->pan == Catch::Approx(-0.6f));

	edits.undo();
	CHECK(project.find_track(kick)->pan == Catch::Approx(0.7f));
	CHECK(project.find_track(hat)->pan == Catch::Approx(0.0f));
}

TEST_CASE("names order the toms before their pitch does")
{
	CHECK(named_height_of("Tom High") == 1);
	CHECK(named_height_of("TomHi") == 1);
	CHECK(named_height_of("TomFloor-Hard") == -1);
	CHECK(named_height_of("LT") == -1);
	CHECK(named_height_of("Tom 2") == 0);

	const auto same_drum = kit_pans({{KitPiece::tom, {900.0, 151.0}, -1}, {KitPiece::tom, {900.0, 151.0}, 1}});
	CHECK(same_drum[1] < 0.0f);
	CHECK(same_drum[0] > 0.0f);

	const auto mixed = kit_pans({{KitPiece::tom, {300.0, 200.0}, -1}, {KitPiece::tom, {200.0, 112.0}, 0}, {KitPiece::tom, {200.0, 117.0}, 0}});
	CHECK(mixed[2] < mixed[1]);
	CHECK(mixed[1] < mixed[0]);
}
