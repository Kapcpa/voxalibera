#include "core/audio/midi_take.h"

#include <algorithm>

namespace
{
	struct Place
	{
		std::int64_t position = 0;
		std::int64_t pass_end = 0;
	};

	bool has_wrapped(const MidiTakeRange& range, std::int64_t heard)
	{
		return range.loop.is_active() && range.start < range.loop.end && heard >= range.loop.end - range.start;
	}

	Place place_of(const MidiTakeRange& range, std::int64_t heard)
	{
		const auto position = range.start + heard;

		if (has_wrapped(range, heard))
			return {range.loop.wrap(position), range.loop.end};

		return {position, has_wrapped(range, range.heard()) ? range.loop.end : range.start + range.heard()};
	}
}

void MidiTake::add(const RecordedMidiEvent& event)
{
	if (event.size == 0) {
		release_all(event.at);
		return;
	}

	const juce::MidiMessage message(event.bytes.data(), (int) event.size, 0.0);

	if (message.isAllNotesOff() || message.isAllSoundOff())
		release_all(event.at);

	if (!message.isNoteOnOrOff())
		return;

	release(message.getChannel(), message.getNoteNumber(), event.at);

	if (message.isNoteOn())
		keys.push_back({event.at, HELD, message.getChannel(), message.getNoteNumber(), message.getFloatVelocity()});
}

void MidiTake::release(int channel, int pitch, std::int64_t at)
{
	for (auto& key : keys)
		if (key.end == HELD && key.channel == channel && key.pitch == pitch)
			key.end = at;
}

void MidiTake::release_all(std::int64_t at)
{
	for (auto& key : keys)
		if (key.end == HELD)
			key.end = at;
}

MidiClip MidiTake::clip(const MidiTakeRange& range, const Tempo& tempo, double sample_rate) const
{
	const auto to_ticks = [&](std::int64_t samples) { return samples_to_ticks(samples, tempo, sample_rate); };
	const auto wrapped = has_wrapped(range, range.heard());
	const auto start = wrapped ? std::min(range.start, range.loop.start) : range.start;
	const auto end = wrapped ? range.loop.end : range.start + range.heard();
	const auto earliest = -ticks_to_samples(EARLY_TICKS, tempo, sample_rate);

	MidiClip clip;
	clip.start = to_ticks(start);
	clip.length = std::max(MidiClip::MIN_LENGTH, to_ticks(end) - clip.start);

	for (const auto& key : keys) {
		const auto pressed = key.start - range.latency;
		const auto released = (key.end == HELD ? range.recorded : key.end) - range.latency;

		if (pressed < earliest || released <= 0 || pressed >= range.heard())
			continue;

		const auto heard = std::max<std::int64_t>(0, pressed);
		const auto place = place_of(range, heard);
		const auto note_end = std::min(place.position + released - heard, place.pass_end);

		Note note;
		note.position = to_ticks(place.position) - clip.start;
		note.length = std::max<std::int64_t>(1, to_ticks(note_end) - to_ticks(place.position));
		note.pitch = key.pitch;
		note.velocity = key.velocity;
		clip.notes.push_back(note);
	}

	std::ranges::stable_sort(clip.notes, {}, &Note::position);
	return clip;
}
