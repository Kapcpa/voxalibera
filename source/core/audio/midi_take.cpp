#include "core/audio/midi_take.h"

#include <algorithm>

namespace
{
	std::vector<RecordedRange> passes_of(const MidiTakeRange& range)
	{
		auto passes = recorded_passes(range.start, range.recorded, range.latency, range.loop);
		const auto reached = passes.back().source_offset + passes.back().length;

		if (reached < range.recorded)
			passes.push_back({range.loop.start, reached, range.recorded - reached});

		return passes;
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

std::vector<MidiClip> MidiTake::passes(const MidiTakeRange& range, const Tempo& tempo, double sample_rate) const
{
	const auto to_ticks = [&](std::int64_t samples) { return samples_to_ticks(samples, tempo, sample_rate); };
	const auto early = ticks_to_samples(EARLY_TICKS, tempo, sample_rate);
	const auto ranges = passes_of(range);
	std::vector<MidiClip> clips;

	for (const auto& pass : ranges) {
		const auto is_last = &pass == &ranges.back();
		MidiClip clip;
		clip.start = to_ticks(pass.start);
		clip.length = std::max(MidiClip::MIN_LENGTH, to_ticks(pass.start + pass.length) - clip.start);
		clip.active = ranges.size() == 1 || pass.start + pass.length == range.loop.end;

		for (const auto& key : keys) {
			const auto pressed = key.start - pass.source_offset;
			const auto released = (key.end == HELD ? range.recorded : key.end) - pass.source_offset;
			const auto opens_next = !is_last && pressed >= pass.length - early && released > pass.length;

			if (pressed < -early || released <= 0 || pressed >= pass.length || opens_next)
				continue;

			const auto start = pass.start + std::max<std::int64_t>(0, pressed);
			const auto end = pass.start + std::min(released, pass.length);

			Note note;
			note.position = to_ticks(start) - clip.start;
			note.length = std::max<std::int64_t>(1, to_ticks(end) - to_ticks(start));
			note.pitch = key.pitch;
			note.velocity = key.velocity;
			clip.notes.push_back(note);
		}

		std::ranges::stable_sort(clip.notes, {}, &Note::position);
		clips.push_back(std::move(clip));
	}

	return clips;
}
