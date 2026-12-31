#include "engine/playback/midi_queue.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double MILLISECONDS_PER_SECOND = 1000.0;
	constexpr int FIRST_SYSTEM_STATUS = 0xf0;

	int sample_of(double milliseconds, double now, int sample_count, double sample_rate)
	{
		const auto age = (now - milliseconds) / MILLISECONDS_PER_SECOND * sample_rate;
		return (int) std::clamp(std::round(sample_count - age), 0.0, (double) (sample_count - 1));
	}
}

bool MidiQueue::push(int source, const juce::MidiMessage& message, double milliseconds)
{
	const auto size = (size_t) message.getRawDataSize();

	if (size == 0 || size > MidiInputEvent::LONGEST || message.getRawData()[0] >= FIRST_SYSTEM_STATUS)
		return false;

	Arrival arrival{{.source = source, .size = size}, milliseconds};
	std::copy_n(message.getRawData(), size, arrival.event.bytes.begin());
	return push(arrival);
}

void MidiQueue::release_keys(int source, double milliseconds)
{
	push({{.source = source}, milliseconds});
}

bool MidiQueue::push(const Arrival& arrival)
{
	const juce::ScopedLock lock(producers);

	if (arrivals.push(arrival))
		return true;

	++dropped;
	release_everything.store(true, std::memory_order_release);
	return false;
}

std::span<const MidiInputEvent> MidiQueue::take(double now_milliseconds, int sample_count, double sample_rate)
{
	if (sample_count <= 0)
		return {};

	const auto releases = release_everything.exchange(false, std::memory_order_acq_rel);
	size_t count = 0;
	int earliest = 0;
	Arrival arrival;

	while (count < CAPACITY && arrivals.pop(arrival)) {
		earliest = std::max(earliest, sample_of(arrival.milliseconds, now_milliseconds, sample_count, sample_rate));
		arrival.event.sample = earliest;
		taken[count++] = arrival.event;
	}

	if (releases)
		taken[count++] = {.sample = sample_count - 1};

	return {taken.data(), count};
}

void MidiQueue::clear()
{
	Arrival arrival;

	while (arrivals.pop(arrival)) {
	}

	release_everything.store(true, std::memory_order_release);
}
