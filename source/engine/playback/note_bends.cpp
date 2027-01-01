#include "engine/playback/note_bends.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace
{
	constexpr int WHEEL_CENTRE = 8192;
	constexpr int WHEEL_MAXIMUM = 16383;
	constexpr int SEVEN_BITS = 0x7f;
	constexpr juce::uint8 SYSTEM_START = 0xf0;
	constexpr juce::uint8 SYSTEM_END = 0xf7;
	constexpr juce::uint8 PRIVATE_USE = 0x7d;
}

float NoteBend::at(std::int64_t position) const
{
	if (position >= end)
		return to;

	return from + (to - from) * (float) std::max<std::int64_t>(0, position - start) / (float) (end - start);
}

const NoteBend* NoteBends::last_before(int pitch, std::int64_t position) const
{
	const auto after = std::ranges::upper_bound(sorted, std::tuple(pitch, position), {}, [](const NoteBend& bend) { return std::tuple(bend.pitch, bend.start); });
	return after == sorted.begin() || std::prev(after)->pitch != pitch ? nullptr : &*std::prev(after);
}

int NoteBends::wheel_at(std::int64_t position) const
{
	const auto* bend = last_before(NoteBend::WHOLE_TRACK, position);

	if (bend == nullptr || wheel_range <= 0)
		return WHEEL_CENTRE;

	return std::clamp(WHEEL_CENTRE + (int) std::lround(bend->at(position) / (float) wheel_range * (float) WHEEL_CENTRE), 0, WHEEL_MAXIMUM);
}

std::optional<VoiceBend> VoiceBend::parse(const juce::uint8* data, int size)
{
	if (size != MESSAGE_SIZE || data[0] != SYSTEM_START || data[1] != PRIVATE_USE)
		return std::nullopt;

	return VoiceBend{data[2], ((data[3] << 7) | data[4]) - WHEEL_CENTRE};
}

void VoiceBend::add_to(juce::MidiBuffer& events, int sample) const
{
	const auto value = std::clamp(steps + WHEEL_CENTRE, 0, WHEEL_MAXIMUM);
	const juce::uint8 message[MESSAGE_SIZE]{SYSTEM_START, PRIVATE_USE, (juce::uint8) pitch, (juce::uint8) (value >> 7), (juce::uint8) (value & SEVEN_BITS), SYSTEM_END};
	events.addEvent(message, MESSAGE_SIZE, sample);
}
