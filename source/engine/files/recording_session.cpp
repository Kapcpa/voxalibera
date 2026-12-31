#include "engine/files/recording_session.h"

#include <algorithm>
#include <array>
#include <cmath>

std::vector<RecordedRange> recorded_passes(std::int64_t start, std::int64_t written, std::int64_t latency, const Transport::Loop& loop)
{
	const auto heard = written - latency;

	if (!loop.is_active() || start >= loop.end || heard <= loop.end - start)
		return {{start, latency, heard}};

	const auto first_pass = loop.end - start;
	const auto full_passes = (heard - first_pass) / loop.length();
	std::vector<RecordedRange> passes{{start, latency, first_pass}};

	for (std::int64_t pass = 0; pass < full_passes; ++pass)
		passes.push_back({loop.start, latency + first_pass + pass * loop.length(), loop.length()});

	return passes;
}

RecordedRange current_pass(std::int64_t start, std::int64_t written, const Transport::Loop& loop)
{
	if (!loop.is_active() || start >= loop.end || written <= loop.end - start)
		return {start, 0, written};

	const auto first_pass = loop.end - start;
	const auto passes = (written - first_pass) / loop.length();
	return {loop.start, first_pass + passes * loop.length(), (written - first_pass) % loop.length()};
}

RecordingSession::RecordingSession() : silence((size_t) SILENCE_SAMPLES, 0.0f)
{
}

void RecordingSession::write(const float* const* inputs, int input_count, int buffer_offset, int sample_count, std::int64_t block_start, std::int64_t record_from, std::span<const MidiInputEvent> midi)
{
	const auto count_in_left = std::max<std::int64_t>(0, record_from - block_start);
	const auto first = (int) std::min<std::int64_t>(count_in_left, sample_count);
	take_events(midi, buffer_offset, sample_count, recorded.load(std::memory_order_relaxed) - count_in_left);

	if (first == sample_count)
		return;

	auto expected = NOT_STARTED;
	start_sample.compare_exchange_strong(expected, block_start + first, std::memory_order_acq_rel);

	for (auto& take : takes)
		for (int offset = first; offset < sample_count; offset += SILENCE_SAMPLES)
			write_take(*take, inputs, input_count, buffer_offset + offset, std::min(SILENCE_SAMPLES, sample_count - offset));

	recorded.fetch_add(sample_count - first, std::memory_order_release);
}

void RecordingSession::take_events(std::span<const MidiInputEvent> midi, int buffer_offset, int sample_count, std::int64_t block_at)
{
	for (const auto& event : midi) {
		const auto sample = event.sample - buffer_offset;

		if (sample < 0 || sample >= sample_count)
			continue;

		for (auto& take : midi_takes)
			if (event.reaches(take->source) && !take->events.push({block_at + sample, event.size, event.bytes}))
				take->dropped.fetch_add(1, std::memory_order_relaxed);
	}
}

void RecordingSession::write_take(RecordingTake& take, const float* const* inputs, int input_count, int offset, int sample_count)
{
	std::array<const float*, RecordingTake::MAX_CHANNELS> sources{};

	for (int channel = 0; channel < take.channels; ++channel) {
		const auto input = take.first_input + channel;
		sources[(size_t) channel] = input < input_count ? inputs[input] + offset : silence.data();
	}

	if (!take.writer->write(sources.data(), sample_count))
		take.dropped_blocks.fetch_add(1, std::memory_order_relaxed);

	take.written.fetch_add(sample_count, std::memory_order_release);
	collect_peaks(take, sources.data(), sample_count);
}

void RecordingSession::collect_peaks(RecordingTake& take, const float* const* channels, int sample_count)
{
	for (int sample = 0; sample < sample_count; ++sample) {
		for (int channel = 0; channel < take.channels; ++channel)
			take.pending_peaks[(size_t) channel] = std::max(take.pending_peaks[(size_t) channel], std::abs(channels[channel][sample]));

		if (++take.pending_peak_samples < RecordingTake::SAMPLES_PER_PEAK)
			continue;

		for (int channel = 0; channel < take.channels; ++channel) {
			take.peaks.push(take.pending_peaks[(size_t) channel]);
			take.pending_peaks[(size_t) channel] = 0.0f;
		}

		take.pending_peak_samples = 0;
	}
}
