#include "core/project/drum_rack_json.h"

#include "core/project/project_json.h"

#include <algorithm>

using namespace project_json;

namespace
{
	juce::var write_note(const Note& note)
	{
		Object object = new juce::DynamicObject();
		object->setProperty("position", (juce::int64) note.position);
		object->setProperty("length", (juce::int64) note.length);
		object->setProperty("pitch", note.pitch);
		object->setProperty("velocity", note.velocity);
		object->setProperty("tune", note.tune);
		object->setProperty("pan", note.pan);
		object->setProperty("decay", note.decay);
		object->setProperty("repeats", note.repeats);
		juce::Array<juce::var> accents;

		for (const auto accent : note.accents)
			accents.add(accent);

		object->setProperty("accents", accents);
		object->setProperty("offset", (juce::int64) note.offset);
		return object.get();
	}

	Note read_note(const juce::var& json)
	{
		Note note;
		note.position = read_samples(json, "position");
		note.length = std::max<std::int64_t>(0, read_samples(json, "length"));
		note.pitch = (int) read(json, "pitch", 0);
		note.velocity = std::clamp((float) read(json, "velocity", 1.0), 0.0f, 1.0f);
		note.tune = (float) read(json, "tune", 0.0);
		note.pan = std::clamp((float) read(json, "pan", 0.0), -2.0f, 2.0f);
		note.decay = std::clamp((float) read(json, "decay", 0.0), -1.0f, 1.0f);
		note.repeats = std::clamp((int) read(json, "repeats", 1), 1, Note::MAX_REPEATS);

		if (const auto* accents = read(json, "accents", {}).getArray())
			for (size_t index = 0; index < std::min(note.accents.size(), (size_t) accents->size()); ++index)
				note.accents[index] = std::clamp((float) (*accents)[(int) index], -1.0f, 1.0f);

		note.offset = note.limited_offset(read_samples(json, "offset"));
		return note;
	}
}

juce::var write_pattern(const Pattern& pattern)
{
	Object object = new juce::DynamicObject();
	object->setProperty("id", pattern.id.value);
	object->setProperty("name", pattern.name);
	object->setProperty("length", (juce::int64) pattern.length);
	object->setProperty("swing", pattern.swing);
	object->setProperty("grid", grid_division_name(pattern.division));
	object->setProperty("triplets", pattern.triplets);
	object->setProperty("notes", write_list(pattern.notes, write_note));
	return object.get();
}

Pattern read_pattern(const juce::var& json)
{
	Pattern pattern;
	pattern.id = PatternId{(int) read(json, "id", 0)};
	pattern.name = read(json, "name", "").toString();
	pattern.length = read_samples(json, "length");
	pattern.swing = std::clamp((float) read(json, "swing", Pattern::NO_SWING), Pattern::NO_SWING, Pattern::MAX_SWING);
	pattern.division = parse_grid_division(read(json, "grid", "").toString()).value_or(pattern.division);
	pattern.triplets = (bool) read(json, "triplets", false);
	pattern.notes = read_list(json, "notes", read_note);
	std::erase_if(pattern.notes, [&](const Note& note) { return note.position < 0 || note.pitch < 0 || note.pitch > Note::MAX_PITCH; });
	std::ranges::stable_sort(pattern.notes, {}, &Note::position);
	return pattern;
}

juce::var write_pattern_clip(const PatternClip& clip)
{
	Object object = new juce::DynamicObject();
	object->setProperty("id", clip.id.value);
	object->setProperty("pattern", clip.pattern.value);
	object->setProperty("start", (juce::int64) clip.start);
	object->setProperty("offset", (juce::int64) clip.offset);
	object->setProperty("length", (juce::int64) clip.length);
	return object.get();
}

PatternClip read_pattern_clip(const juce::var& json)
{
	return {ClipId{(int) read(json, "id", 0)}, PatternId{(int) read(json, "pattern", 0)}, read_samples(json, "start"), read_samples(json, "offset"), read_samples(json, "length")};
}

juce::var write_sample(const DrumSample& sample)
{
	Object object = new juce::DynamicObject();
	object->setProperty("file", sample.file);
	object->setProperty("pitch", sample.pitch);
	object->setProperty("tune", sample.tune);
	object->setProperty("decay", sample.decay);
	object->setProperty("choke-group", sample.choke_group);
	return object.get();
}

DrumSample read_sample(const juce::var& json)
{
	DrumSample sample;
	sample.file = read(json, "file", "").toString();
	sample.pitch = std::clamp((int) read(json, "pitch", DrumSample::FIRST_PITCH), 0, Note::MAX_PITCH);
	sample.tune = (float) read(json, "tune", 0.0);
	sample.decay = std::clamp((float) read(json, "decay", 1.0), 0.0f, 1.0f);
	sample.choke_group = std::max(0, (int) read(json, "choke-group", DrumSample::NO_CHOKE));
	return sample;
}
