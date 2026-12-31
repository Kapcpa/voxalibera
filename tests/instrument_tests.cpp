#include "core/automation/parameter_automation.h"
#include "core/editing/chain_editor.h"
#include "core/editing/track_editor.h"
#include "core/saving/project_file.h"
#include "engine/plugins/builtin/synth.h"
#include "engine/plugins/plugin_chain.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace
{
	constexpr double RATE = 48000.0;
	constexpr int BLOCK = 512;
	constexpr int CHANNEL = 1;
	constexpr int A4 = 69;
	constexpr float SILENCE = 1.0e-6f;

	std::shared_ptr<Synth> ready_synth()
	{
		auto synth = std::make_shared<Synth>();
		synth->prepare({RATE, 2048});
		return synth;
	}

	void set(Synth& synth, const juce::String& key, float value)
	{
		synth.set_parameter(*synth.parameters()[(size_t) synth.parameter_index(key)], value);
	}

	std::vector<float> play(PluginChain& chain, const juce::MidiBuffer& events, int blocks, const ChainAutomation& automation = {})
	{
		std::vector<float> heard;

		for (int block = 0; block < blocks; ++block) {
			juce::AudioBuffer<float> buffer(2, BLOCK);
			buffer.clear();
			chain.process(buffer, BLOCK, {}, automation, block == 0 ? &events : nullptr);
			heard.insert(heard.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + BLOCK);
		}

		return heard;
	}

	float loudest(const std::vector<float>& samples, size_t from, size_t to)
	{
		float peak = 0.0f;

		for (auto index = from; index < to; ++index)
			peak = std::max(peak, std::abs(samples[index]));

		return peak;
	}

	juce::MidiBuffer note_on(int pitch, int sample)
	{
		juce::MidiBuffer events;
		events.addEvent(juce::MidiMessage::noteOn(CHANNEL, pitch, 1.0f), sample);
		return events;
	}

	PluginChain chain_of(const std::shared_ptr<Synth>& synth)
	{
		return PluginChain({{synth, false, 1, true}});
	}

	Plugin plugin_named(const char* name)
	{
		Plugin plugin;
		plugin.format = "builtin";
		plugin.identifier = name;
		plugin.name = name;
		return plugin;
	}

	struct Song
	{
		Project project;
		EditHistory edits{project};
		Selection selection;
		TrackEditor tracks{project, edits, selection};
		ChainEditor chains{project, edits, selection};
		TrackId keys = tracks.add({"Keys", TrackChannels::mono, {}, TrackKind::instrument});
	};
}

TEST_CASE("a note starts on its sample and has its pitch")
{
	const auto synth = ready_synth();
	set(*synth, "wave", 0.0f);
	auto chain = chain_of(synth);
	const auto heard = play(chain, note_on(A4, 300), 94);

	CHECK(loudest(heard, 0, 300) < SILENCE);
	CHECK(loudest(heard, 300, 400) > 0.0f);

	int rising = 0;

	for (size_t index = 1; index < heard.size(); ++index)
		rising += heard[index - 1] < 0.0f && heard[index] >= 0.0f ? 1 : 0;

	CHECK(std::abs(rising - 440) <= 3);
}

TEST_CASE("events keep their place when automation splits the block")
{
	const auto synth = ready_synth();
	auto chain = chain_of(synth);
	AutomationCurve volume;
	volume.points = {{0, 0.9f, 0.0f}};
	const auto heard = play(chain, note_on(A4, 300), 1, {{{synth->parameter_index("volume"), volume}}});

	CHECK(loudest(heard, 0, 300) < SILENCE);
	CHECK(loudest(heard, 300, 400) > 0.0f);
}

TEST_CASE("a chain stays awake while a key is down and sleeps after the release")
{
	const auto synth = ready_synth();
	set(*synth, "attack", 5000.0f);
	set(*synth, "release", 50.0f);
	auto chain = chain_of(synth);
	const auto held = play(chain, note_on(A4, 0), 400);
	CHECK(loudest(held, held.size() - BLOCK, held.size()) > 0.1f);

	juce::MidiBuffer off;
	off.addEvent(juce::MidiMessage::noteOff(CHANNEL, A4), 0);
	const auto released = play(chain, off, 40);
	CHECK(loudest(released, released.size() - BLOCK, released.size()) < SILENCE);
}

TEST_CASE("the pedal holds notes, and all notes off ends them")
{
	const auto synth = ready_synth();
	set(*synth, "release", 20.0f);
	auto chain = chain_of(synth);
	auto events = note_on(A4, 0);
	events.addEvent(juce::MidiMessage::controllerEvent(CHANNEL, 64, 127), 1);
	events.addEvent(juce::MidiMessage::noteOff(CHANNEL, A4), 2);
	const auto held = play(chain, events, 20);
	CHECK(loudest(held, held.size() - BLOCK, held.size()) > 0.05f);

	juce::MidiBuffer off;
	off.addEvent(juce::MidiMessage::allNotesOff(CHANNEL), 0);
	const auto ended = play(chain, off, 20);
	CHECK(loudest(ended, ended.size() - BLOCK, ended.size()) < SILENCE);
}

TEST_CASE("more keys than voices still play the newest one")
{
	const auto synth = ready_synth();
	auto chain = chain_of(synth);
	juce::MidiBuffer events;

	for (int pitch = 40; pitch < 40 + (int) Synth::VOICES + 4; ++pitch)
		events.addEvent(juce::MidiMessage::noteOn(CHANNEL, pitch, 0.5f), 0);

	play(chain, events, 4);
	juce::MidiBuffer off;

	for (int pitch = 40; pitch < 40 + (int) Synth::VOICES + 3; ++pitch)
		off.addEvent(juce::MidiMessage::noteOff(CHANNEL, pitch), 0);

	const auto last = play(chain, off, 100);
	CHECK(loudest(last, last.size() - BLOCK, last.size()) > 0.01f);
}

TEST_CASE("an instrument is part of its track but not of the effects")
{
	Song song;
	const auto* keys = song.project.find_track(song.keys);
	CHECK(keys->channels == TrackChannels::stereo);
	CHECK_FALSE(keys->input.is_connected());

	const auto synth = song.chains.set_instrument(song.keys, plugin_named("synth"));
	const auto reverb = song.chains.add(song.keys, plugin_named("reverb"));
	REQUIRE(synth.is_valid());
	CHECK(song.project.find_track_of(synth) == keys);
	CHECK(keys->plugins.size() == 1);
	CHECK(belongs_to(ParameterAddress::effect_of(synth, "cutoff"), *keys));

	song.chains.move(synth, song.keys, 1);
	CHECK(is_instrument(*keys, synth));

	song.chains.remove(synth);
	CHECK_FALSE(keys->instrument);
	CHECK(song.project.find_plugin(reverb) != nullptr);

	song.edits.undo();
	CHECK(is_instrument(*song.project.find_track(song.keys), synth));

	const auto guitar = song.tracks.add({"Guitar", TrackChannels::mono, {}});
	CHECK_FALSE(song.chains.set_instrument(guitar, plugin_named("synth")).is_valid());
}

TEST_CASE("an instrument track survives writing and reading back")
{
	Song song;
	const auto synth = song.chains.set_instrument(song.keys, plugin_named("synth"));
	const auto loaded = read_project(write_project(song.project, "test"));

	REQUIRE(loaded);
	CHECK(loaded->problems.isEmpty());
	const auto& track = loaded->project.tracks.front();
	CHECK(track.kind == TrackKind::instrument);
	CHECK(track.channels == TrackChannels::stereo);
	CHECK(is_instrument(track, synth));
	CHECK(track.instrument->identifier == "synth");
	CHECK(loaded->project.next_id > synth.value);
}

TEST_CASE("an instrument track is armed and keeps its MIDI input")
{
	Song song;
	song.selection.select_only(song.keys);
	song.tracks.toggle_selected(&Track::armed, "Arm Track");
	CHECK(song.project.find_track(song.keys)->armed);

	for (const auto& input : {TrackMidiInput{}, TrackMidiInput{TrackMidiInput::Kind::none, {}}, TrackMidiInput{TrackMidiInput::Kind::device, "Keystation 49"}}) {
		song.tracks.change_settings(song.keys, {"Piano", TrackChannels::mono, {}, TrackKind::instrument, input});
		const auto* track = song.project.find_track(song.keys);
		CHECK(track->channels == TrackChannels::stereo);
		CHECK_FALSE(track->input.is_connected());
		CHECK(read_project(write_project(song.project, "test"))->project.tracks.front().midi_input == input);
	}
}
