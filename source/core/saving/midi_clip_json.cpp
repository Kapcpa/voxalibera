#include "core/saving/midi_clip_json.h"

#include "core/saving/project_json.h"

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

		if (note.is_slide)
			object->setProperty("slide", true);

		return object.get();
	}

	Note read_note(const juce::var& json)
	{
		Note note;
		note.position = read_samples(json, "position");
		note.length = std::max<std::int64_t>(1, read_samples(json, "length"));
		note.pitch = (int) read(json, "pitch", -1);
		note.velocity = std::clamp((float) read(json, "velocity", 1.0), 0.0f, 1.0f);
		note.is_slide = (bool) read(json, "slide", false);
		return note;
	}
}

juce::var write_midi_clip(const MidiClip& clip)
{
	Object object = new juce::DynamicObject();
	object->setProperty("id", clip.id.value);
	object->setProperty("start", (juce::int64) clip.start);
	object->setProperty("offset", (juce::int64) clip.offset);
	object->setProperty("length", (juce::int64) clip.length);
	object->setProperty("velocity-offset", clip.velocity_offset);
	object->setProperty("lane", clip.lane);
	object->setProperty("active", clip.active);
	object->setProperty("notes", write_list(clip.notes, write_note));
	return object.get();
}

MidiClip read_midi_clip(const juce::var& json)
{
	MidiClip clip{ClipId{(int) read(json, "id", 0)}, read_samples(json, "start"), read_samples(json, "offset"), read_samples(json, "length"), read_list(json, "notes", read_note), std::clamp((int) read(json, "velocity-offset", 0), -MidiClip::MAX_VELOCITY, MidiClip::MAX_VELOCITY)};
	std::erase_if(clip.notes, [](const Note& note) { return note.pitch < 0 || note.pitch > Note::MAX_PITCH; });
	std::ranges::stable_sort(clip.notes, {}, &Note::position);
	clip.lane = std::max(0, (int) read(json, "lane", 0));
	clip.active = (bool) read(json, "active", true);
	clip.number_notes();
	return clip;
}
