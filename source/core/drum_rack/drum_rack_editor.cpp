#include "core/drum_rack/drum_rack_editor.h"

#include "core/drum_rack/kit_panning.h"
#include "core/media/sample_pool.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr auto DEFAULT_NAME = "Drums";
	constexpr auto FIRST_PATTERN_NAME = "A";

	constexpr float SEMITONES_PER_OCTAVE = 12.0f;

	KitSound kit_sound_of(const Track& sound, const juce::File& file)
	{
		KitSound kit_sound;
		const auto is_named = kit_piece_of(sound.name) != KitPiece::unknown;
		const auto name = is_named ? sound.name : file.getFileNameWithoutExtension();
		kit_sound.piece = kit_piece_of(name);
		kit_sound.named_height = named_height_of(name);

		if (const auto sample = SamplePool().get(file)) {
			const auto tuning = std::exp2(sound.sample.tune / SEMITONES_PER_OCTAVE);
			kit_sound.character = character_of(*sample);
			kit_sound.character.brightness *= tuning;
			kit_sound.character.pitch *= tuning;
		}

		return kit_sound;
	}

	int free_pitch(const Track& rack)
	{
		const auto is_free = [&](int pitch) {
			const auto has_notes = std::ranges::any_of(rack.patterns, [pitch](const Pattern& pattern) { return std::ranges::find(pattern.notes, pitch, &Note::pitch) != pattern.notes.end(); });
			return !has_notes && std::ranges::none_of(rack.sounds, [pitch](const Track& sound) { return sound.sample.pitch == pitch; });
		};

		for (int offset = 0; offset <= Note::MAX_PITCH; ++offset)
			if (const auto pitch = (DrumSample::FIRST_PITCH + offset) % (Note::MAX_PITCH + 1); is_free(pitch))
				return pitch;

		return Project::NOT_FOUND;
	}
}

DrumRackEditor::DrumRackEditor(Project& project, EditHistory& edits, TrackEditor& tracks) : project(project), edits(edits), tracks(tracks)
{
}

juce::String DrumRackEditor::next_default_name() const
{
	const auto racks = std::ranges::count(project.tracks, TrackKind::drum_rack, &Track::kind);
	return racks == 0 ? juce::String(DEFAULT_NAME) : juce::String(DEFAULT_NAME) + " " + juce::String(racks + 1);
}

TrackId DrumRackEditor::add_rack(const juce::String& name, std::int64_t start)
{
	const auto bar = ticks_per_bar(project.tempo.signature);

	Pattern pattern;
	pattern.name = FIRST_PATTERN_NAME;
	pattern.length = bar;

	auto edit = edits.begin("Add Drum Rack");
	const auto rack = tracks.add(edit, {name.isNotEmpty() ? name : next_default_name(), TrackChannels::stereo, {TrackInput::NONE}});
	edit.set(rack, &Track::kind, TrackKind::drum_rack);

	PatternClip clip;
	clip.pattern = edit.add_pattern(rack, pattern, 0);
	clip.start = start / bar * bar;
	clip.length = pattern.length;
	edit.add_pattern_clip(rack, clip);
	return rack;
}

TrackId DrumRackEditor::add_sound(Edit& edit, TrackId rack_id, const juce::String& name, const juce::String& file)
{
	const auto* rack = project.find_track(rack_id);

	if (rack == nullptr || rack->kind != TrackKind::drum_rack)
		return {};

	Track sound;
	sound.name = name;
	sound.colour = rack->colour;
	sound.channels = TrackChannels::stereo;
	sound.input = {TrackInput::NONE};
	sound.sample.file = file;
	sound.sample.pitch = free_pitch(*rack);
	return sound.sample.pitch == Project::NOT_FOUND ? TrackId{} : edit.add_sound(rack_id, sound, rack->sounds.size());
}

void DrumRackEditor::change_sample(TrackId id, const juce::String& action_name, const juce::String& merge_key, const std::function<void(DrumSample&)>& change)
{
	const auto* sound = project.find_track(id);

	if (sound == nullptr)
		return;

	auto sample = sound->sample;
	change(sample);

	if (sample != sound->sample)
		edits.begin(action_name, merge_key.isEmpty() ? merge_key : merge_key + ":" + juce::String(id.value)).set(id, &Track::sample, sample);
}

void DrumRackEditor::set_file(TrackId sound, const juce::String& file)
{
	change_sample(sound, "Replace Sample", {}, [&](DrumSample& sample) { sample.file = file; });
}

void DrumRackEditor::set_tune(TrackId sound, float tune)
{
	change_sample(sound, "Sound Tune", "tune", [&](DrumSample& sample) { sample.tune = std::clamp(tune, -MAX_TUNE, MAX_TUNE); });
}

void DrumRackEditor::set_decay(TrackId sound, float decay)
{
	change_sample(sound, "Sound Decay", "decay", [&](DrumSample& sample) { sample.decay = std::clamp(decay, 0.0f, 1.0f); });
}

void DrumRackEditor::set_choke_group(TrackId sound, int group)
{
	change_sample(sound, "Choke Group", {}, [&](DrumSample& sample) { sample.choke_group = std::clamp(group, DrumSample::NO_CHOKE, CHOKE_GROUPS); });
}

void DrumRackEditor::pan_kit(TrackId id)
{
	const auto* rack = std::as_const(project).find_track(id);

	if (rack == nullptr || rack->sounds.empty())
		return;

	std::vector<TrackId> ids;
	std::vector<KitSound> sounds;

	for (const auto& sound : rack->sounds) {
		ids.push_back(sound.id);
		sounds.push_back(kit_sound_of(sound, project.folder.getChildFile(sound.sample.file)));
	}

	const auto pans = kit_pans(sounds);
	auto edit = edits.begin("Pan Kit");

	for (size_t index = 0; index < ids.size(); ++index)
		edit.set(ids[index], &Track::pan, pans[index]);
}
