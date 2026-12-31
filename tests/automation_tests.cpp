#include "core/automation/automation_editor.h"
#include "core/project/edit_history.h"
#include "engine/playback/mix_renderer.h"
#include "engine/plugins/builtin/limiter.h"
#include "engine/plugins/plugin_chain.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

using Catch::Approx;

namespace
{
	constexpr int LENGTH = 4096;
	constexpr int LATENCY = 300;

	std::vector<float> render(MixRenderer& renderer, const EngineSnapshot& snapshot, Transport::Block block, int count)
	{
		std::vector<float> ones((size_t) count, 1.0f), left((size_t) count), right((size_t) count);
		const float* inputs[]{ones.data(), ones.data()};
		float* outputs[]{left.data(), right.data()};
		renderer.render(snapshot, {inputs, 2}, outputs, 2, count, block);
		return left;
	}

	TrackPlayback live_track()
	{
		TrackPlayback track;
		track.channels = 2;
		track.monitors_input = true;
		return track;
	}

	class PositionProbe : public PluginProcessor
	{
	public:
		explicit PositionProbe(int latency) : latency(latency) {}

		void prepare(const PluginProcessContext&) override {}
		void follow_automation(std::span<const ParameterCurve>, std::int64_t position) override { positions.push_back(position); }
		void process(juce::AudioBuffer<float>&, int, const PluginPlayhead&) override {}
		int latency_samples() const override { return latency; }

		std::vector<std::int64_t> positions;

	private:
		int latency;
	};
}

TEST_CASE("an automation curve holds its ends, joins its points and can jump and bend")
{
	const AutomationCurve curve{{{100, 1.0f, 0.0f}, {200, 3.0f, 0.0f}, {200, 5.0f, 0.5f}, {300, 9.0f, 0.0f}}};

	CHECK(curve.value_at(0) == Approx(1.0f));
	CHECK(curve.value_at(150) == Approx(2.0f));
	CHECK(curve.value_at(199) == Approx(2.98f));
	CHECK(curve.value_at(200) == Approx(5.0f));
	CHECK(curve.value_at(250) == Approx(5.0f + 4.0f / 16.0f));
	CHECK(curve.value_at(1000) == Approx(9.0f));
}

TEST_CASE("volume automation follows the song, in the same way for any block size")
{
	auto track = live_track();
	track.volume.points = {{0, 0.0f, 0.0f}, {LENGTH, 1.0f, 0.0f}};
	EngineSnapshot whole;
	whole.tracks.push_back(track);
	MixRenderer renderer;
	const auto at_once = render(renderer, whole, {.playing = true, .start = 0}, LENGTH);

	for (const auto sample : {512, 2048, 4000})
		CHECK(juce::Decibels::gainToDecibels(at_once[(size_t) sample]) == Approx(fader_level((float) sample / LENGTH)).margin(0.05));

	track.ramp = std::make_shared<StereoRampedGain>();
	EngineSnapshot split;
	split.tracks.push_back(track);

	for (int start = 0; start < LENGTH; start += 128) {
		const auto part = render(renderer, split, {.playing = true, .start = start}, 128);
		CHECK(part[64] == Approx(at_once[(size_t) start + 64]));
	}
}

TEST_CASE("a fader glides to its new place instead of jumping")
{
	EngineSnapshot snapshot;
	snapshot.tracks.push_back(live_track());
	MixRenderer renderer;
	render(renderer, snapshot, {.playing = false}, 256);
	snapshot.tracks[0].gains = {0.0f, 0.0f};
	const auto sound = render(renderer, snapshot, {.playing = false}, 2 * RampedGain::GLIDE_SAMPLES);

	auto biggest_step = 1.0f - sound.front();

	for (size_t sample = 1; sample < sound.size(); ++sample)
		biggest_step = std::max(biggest_step, std::abs(sound[sample] - sound[sample - 1]));

	CHECK(biggest_step < 0.002f);
	CHECK(sound.back() == Approx(0.0f));
}

TEST_CASE("removing volume automation never gets louder than either level")
{
	EngineSnapshot snapshot;
	snapshot.tracks.push_back(live_track());
	snapshot.tracks[0].volume.points = {{0, fader_position(-20.0f), 0.0f}};
	MixRenderer renderer;
	render(renderer, snapshot, {.playing = true}, 256);
	snapshot.tracks[0].volume = {};
	snapshot.tracks[0].gains = {0.1f, 0.1f};

	for (const auto sample : render(renderer, snapshot, {.playing = true, .start = 256}, 2048))
		REQUIRE(sample == Approx(0.1f).margin(0.001));
}

TEST_CASE("each effect in a chain is automated at the time of the sound it gets, also around a loop")
{
	const auto first = std::make_shared<PositionProbe>(LATENCY);
	const auto second = std::make_shared<PositionProbe>(0);
	auto track = live_track();
	track.plugins = std::make_shared<PluginChain>(std::vector<PluginChain::Slot>{{first, false}, {second, false}});
	track.effects = {{{0, {}}}, {{0, {}}}};
	EngineSnapshot snapshot;
	snapshot.tracks.push_back(track);
	MixRenderer renderer;
	render(renderer, snapshot, {.playing = true, .start = 1000, .length = 512, .loop = {true, 500, 1512}}, 512);

	CHECK(first->positions == std::vector<std::int64_t>{1300, 544});
	CHECK(second->positions == std::vector<std::int64_t>{1000, 1256});
}

TEST_CASE("an automated effect parameter moves without touching what the user chose")
{
	const auto limiter = std::make_shared<Limiter>();
	limiter->prepare({48000.0, 2048});
	const auto state = limiter->get_state();
	const auto ceiling = limiter->parameter_index("ceiling");
	const auto& parameter = *limiter->parameters()[(size_t) ceiling];
	const std::vector<ParameterCurve> curves{{ceiling, {{{0, 0.0f, 0.0f}, {100, 1.0f, 0.0f}}}}};

	limiter->follow_automation(curves, 50);
	CHECK(parameter.value() == Approx(-6.0f));
	CHECK(limiter->get_state() == state);

	limiter->follow_automation({}, 50);
	CHECK(parameter.value() == Approx(-1.0f));
	CHECK(limiter->parameter_index("nothing") == PluginProcessor::NO_PARAMETER);
}

TEST_CASE("automation can be undone and goes away and comes back with its effect")
{
	Project project;
	EditHistory history(project);
	const AutomationCurve curve{{{0, 0.5f, 0.0f}}};
	const auto track = history.begin("Add").add_track({}, 0);
	const auto plugin = history.begin("Add").add_plugin(track, {}, 0);
	const auto drive = ParameterAddress::effect_of(plugin, "drive");
	const auto volume = ParameterAddress::volume_of(track);

	history.begin("Automate").set_automation(drive, curve);
	history.begin("Automate").set_automation(volume, curve);
	CHECK(automation_of(project, volume) == curve);
	history.undo();
	CHECK(automation_of(project, volume).is_empty());

	history.begin("Remove").remove_plugin(plugin);
	CHECK(automation_of(project, drive).is_empty());
	CHECK_FALSE(can_automate(project, drive));
	history.undo();
	CHECK(automation_of(project, drive) == curve);
	history.undo();
	CHECK(project.find_plugin(plugin)->automation.empty());
}

TEST_CASE("automation points are drawn, moved between their neighbours, bent and deleted")
{
	Project project;
	EditHistory history(project);
	AutomationEditor editor(project, history);
	const auto track = history.begin("Add").add_track({}, 0);
	const auto pan = ParameterAddress::pan_of(track);

	editor.add_point(pan, {1920, 0.5f, 0.0f}, "first");
	CHECK(editor.add_point(pan, {0, -0.5f, 0.0f}, "second") == 0);
	CHECK(editor.add_point(pan, {960, 0.0f, 0.0f}, "third") == 1);

	editor.move_point(pan, 1, 5000, 0.25f, "third");
	CHECK(automation_of(project, pan).points[1] == AutomationPoint{1920, 0.25f, 0.0f});
	history.undo();
	CHECK(automation_of(project, pan).points.size() == 2);

	editor.set_bend(pan, 0, 3.0f, "bend");
	CHECK(automation_of(project, pan).points[0].bend == Approx(1.0f));
	editor.remove_point(pan, 0);
	CHECK(automation_of(project, pan).points == std::vector<AutomationPoint>{{1920, 0.5f, 0.0f}});
	editor.clear(pan);
	CHECK(automation_of(project, pan).is_empty());
}

TEST_CASE("an expanded track shows the lanes picked for it, without those of a removed effect")
{
	Project project;
	EditHistory history(project);
	AutomationEditor editor(project, history);
	const auto id = history.begin("Add").add_track({}, 0);
	const auto plugin = history.begin("Add").add_plugin(id, {}, 0);
	const auto volume = ParameterAddress::volume_of(id);
	const auto pan = ParameterAddress::pan_of(id);
	const auto drive = ParameterAddress::effect_of(plugin, "drive");
	const auto shown = [&] { return shown_automation(*project.find_track(id)); };

	editor.add_lane(id, volume);
	editor.add_lane(id, volume);
	CHECK(shown().empty());
	history.begin("Expand").set(id, &Track::expanded, true);
	CHECK(shown() == std::vector{volume});

	editor.add_lane(id, drive);
	editor.change_lane(id, volume, drive);
	CHECK(shown() == std::vector{volume, drive});
	editor.change_lane(id, volume, pan);
	CHECK(shown() == std::vector{pan, drive});

	history.begin("Remove").remove_plugin(plugin);
	CHECK(shown() == std::vector{pan});
	history.undo();
	editor.remove_lane(id, pan);
	CHECK(shown() == std::vector{drive});
}

TEST_CASE("removing a lane removes its automation, and a curve is never left without a lane")
{
	Project project;
	EditHistory history(project);
	AutomationEditor editor(project, history);
	const auto id = history.begin("Add").add_track({}, 0);
	const auto volume = ParameterAddress::volume_of(id);
	const auto pan = ParameterAddress::pan_of(id);
	const auto shown = [&] { return shown_automation(*project.find_track(id)); };

	history.begin("Expand").set(id, &Track::expanded, true);
	editor.add_point(volume, {0, -6.0f, 0.0f}, "point");
	CHECK(shown() == std::vector{volume});
	editor.change_lane(id, volume, pan);
	CHECK(shown() == std::vector{volume, pan});

	const auto curve = automation_of(project, volume);
	editor.remove_lane(id, volume);
	CHECK(shown() == std::vector{pan});
	CHECK(automation_of(project, volume).is_empty());
	history.undo();
	CHECK(shown() == std::vector{volume, pan});
	CHECK(automation_of(project, volume) == curve);
}

TEST_CASE("fader positions turn back into the same level")
{
	for (const auto level_db : {-60.0f, -30.0f, -12.0f, 0.0f, 6.0f})
		CHECK(fader_level(fader_position(level_db)) == Approx(level_db).margin(0.001));

	CHECK(fader_position(FADER_CENTRE_DB) == Approx(0.5f));
}
