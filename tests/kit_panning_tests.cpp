#include "core/drum_rack/drum_rack_editor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace
{
	constexpr double RATE = 48000.0;

	double brightness_of_sine(double frequency)
	{
		juce::AudioBuffer<float> audio(1, 9600);

		for (int index = 0; index < audio.getNumSamples(); ++index)
			audio.setSample(0, index, (float) std::sin(juce::MathConstants<double>::twoPi * frequency * index / RATE));

		return brightness_of(SampleData(audio, RATE));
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
	CHECK(kit_piece_of("Custom") == KitPiece::unknown);
	CHECK(kit_piece_of("That Pride") == KitPiece::unknown);
	CHECK(kit_piece_of("sample_03") == KitPiece::unknown);
	CHECK(kit_piece_of("") == KitPiece::unknown);
}

TEST_CASE("brightness follows the pitch of a sample")
{
	CHECK(brightness_of_sine(100.0) == Catch::Approx(100.0).epsilon(0.1));
	CHECK(brightness_of_sine(5000.0) == Catch::Approx(5000.0).epsilon(0.1));
	CHECK(brightness_of(SampleData(juce::AudioBuffer<float>(1, 100), RATE)) < 50000.0);
}

TEST_CASE("a kit is spread like it stands and the audience sees it mirrored")
{
	const std::vector<KitSound> kit{{KitPiece::middle, 80.0}, {KitPiece::hat, 9000.0}, {KitPiece::tom, 90.0}, {KitPiece::tom, 200.0}, {KitPiece::tom, 140.0}, {KitPiece::crash, 6000.0}, {KitPiece::ride, 5000.0}};
	const auto drummer = kit_pans(kit, KitView::drummer);
	const auto audience = kit_pans(kit, KitView::audience);

	CHECK(drummer[0] == Catch::Approx(0.0f));
	CHECK(drummer[1] < 0.0f);
	CHECK(drummer[3] < drummer[4]);
	CHECK(drummer[4] < drummer[2]);
	CHECK(drummer[5] < 0.0f);
	CHECK(drummer[6] > 0.0f);

	for (size_t index = 0; index < kit.size(); ++index)
		CHECK(audience[index] == Catch::Approx(-drummer[index]));
}

TEST_CASE("unknown sounds stay in the center when low and spread to both sides when high")
{
	const auto pans = kit_pans({{KitPiece::unknown, 60.0}, {KitPiece::unknown, 9000.0}, {KitPiece::unknown, 7000.0}, {KitPiece::unknown, 0.0}}, KitView::drummer);
	CHECK(pans[0] == Catch::Approx(0.0f));
	CHECK(pans[1] == Catch::Approx(0.4f));
	CHECK(pans[2] < -0.3f);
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

	drums.pan_kit(rack, KitView::drummer);
	CHECK(project.find_track(kick)->pan == Catch::Approx(0.0f));
	CHECK(project.find_track(hat)->pan == Catch::Approx(-0.3f));
	CHECK(project.find_track(renamed)->pan == Catch::Approx(-0.3f));

	edits.undo();
	CHECK(project.find_track(kick)->pan == Catch::Approx(0.7f));
	CHECK(project.find_track(hat)->pan == Catch::Approx(0.0f));
}
