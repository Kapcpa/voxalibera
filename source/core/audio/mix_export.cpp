#include "core/audio/mix_export.h"

#include "engine/playback/mix_renderer.h"

#include <algorithm>

namespace
{
	constexpr int CHANNELS = 2;
	constexpr int STOP_TIMEOUT_MILLISECONDS = 5000;
	constexpr float SILENCE = 1.0e-5f;
	constexpr float RINGING = 2.5e-4f;
	constexpr double LONGEST_RING_SECONDS = 30.0;
	constexpr auto WRITE_PROBLEM = "Couldn't write the file. Is the disk full?";
	constexpr float LEAST_SIGNIFICANT_BIT_16 = 1.0f / 32768.0f;

	juce::AudioFormatWriterOptions writer_options(const ExportJob& job)
	{
		const auto options = juce::AudioFormatWriterOptions().withSampleRate(job.sample_rate).withNumChannels(CHANNELS).withBitsPerSample(job.bit_depth);

		if (job.bit_depth == export_format::FLOAT_32_BIT)
			return options.withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);

		return options;
	}
}

MixExport::MixExport() : juce::Thread("Mix export")
{
}

MixExport::~MixExport()
{
	stopThread(STOP_TIMEOUT_MILLISECONDS);
}

void MixExport::start(ExportJob new_job)
{
	stopThread(STOP_TIMEOUT_MILLISECONDS);
	job = std::move(new_job);
	result = {};
	rendered = 0.0;
	done = false;
	startThread();
}

void MixExport::cancel()
{
	signalThreadShouldExit();
}

std::optional<ExportResult> MixExport::take_result()
{
	if (!done.load(std::memory_order_acquire))
		return std::nullopt;

	stopThread(STOP_TIMEOUT_MILLISECONDS);
	done = false;
	job = {};
	return result;
}

void MixExport::run()
{
	result = render();
	done.store(true, std::memory_order_release);
}

ExportResult MixExport::render()
{
	juce::TemporaryFile temporary(job.file);
	std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();

	if (stream == nullptr)
		return failure("Couldn't write to " + job.file.getParentDirectory().getFullPathName() + ".");

	auto writer = juce::WavAudioFormat().createWriterFor(stream, writer_options(job));

	if (writer == nullptr)
		return failure("Couldn't create a WAV file with these settings.");

	const auto renderer = std::make_unique<MixRenderer>();
	juce::AudioBuffer<float> mix(CHANNELS, MixRenderer::CHUNK_SAMPLES);
	const auto clips_end = job.start + job.length;
	const auto end = clips_end + job.tail;
	const auto first = job.start - job.pre_roll;
	const auto total = (double) (end - first);
	const auto has_notes = std::ranges::any_of(job.snapshot->tracks, [](const TrackPlayback& track) { return !track.notes.empty(); });
	const auto latest_end = has_notes ? end + (std::int64_t) (LONGEST_RING_SECONDS * job.sample_rate) : end;
	auto peak = 0.0f;
	auto still_rings = false;
	std::int64_t unwritten_silence = 0;

	for (auto position = first; position < end || (still_rings && position < latest_end);) {
		if (threadShouldExit())
			return {ExportResult::Outcome::cancelled, job.file, 0.0f, false, {}};

		const auto playing = position < clips_end;
		const auto chunk_end = std::min(position + MixRenderer::CHUNK_SAMPLES, playing ? clips_end : position < end ? end
																													: latest_end);
		const auto count = (int) (chunk_end - position);
		renderer->render(*job.snapshot, {}, mix.getArrayOfWritePointers(), CHANNELS, count, {.playing = playing, .start = position});

		const auto block_start = position;
		position = chunk_end;
		const auto skip = (int) std::clamp<std::int64_t>(job.start - block_start, 0, count);
		const auto audible = count - skip;

		if (audible == 0)
			continue;

		const auto block_peak = mix.getMagnitude(skip, audible);
		still_rings = block_peak >= RINGING;

		if (!playing && block_peak < SILENCE) {
			unwritten_silence += audible;
			continue;
		}

		peak = std::max(peak, block_peak);

		if (!write_silence(*writer, unwritten_silence))
			return failure(WRITE_PROBLEM);

		unwritten_silence = 0;

		if (job.bit_depth == export_format::DITHERED_16_BIT)
			add_dither(mix, skip, audible);

		if (!writer->writeFromAudioSampleBuffer(mix, skip, audible))
			return failure(WRITE_PROBLEM);

		rendered.store(std::min(1.0, (double) (position - first) / total), std::memory_order_relaxed);
	}

	writer.reset();

	if (!temporary.overwriteTargetFileWithTemporary())
		return failure("Couldn't replace " + job.file.getFullPathName() + ".");

	const auto clipped = peak > 1.0f && job.bit_depth != export_format::FLOAT_32_BIT;
	return {ExportResult::Outcome::finished, job.file, peak, clipped, {}};
}

bool MixExport::write_silence(juce::AudioFormatWriter& writer, std::int64_t count)
{
	juce::AudioBuffer<float> silence(CHANNELS, MixRenderer::CHUNK_SAMPLES);

	while (count > 0) {
		const auto chunk = (int) std::min<std::int64_t>(count, MixRenderer::CHUNK_SAMPLES);
		silence.clear();

		if (job.bit_depth == export_format::DITHERED_16_BIT)
			add_dither(silence, 0, chunk);

		if (!writer.writeFromAudioSampleBuffer(silence, 0, chunk))
			return false;

		count -= chunk;
	}

	return true;
}

ExportResult MixExport::failure(const juce::String& problem) const
{
	return {ExportResult::Outcome::failed, job.file, 0.0f, false, problem};
}

void MixExport::add_dither(juce::AudioBuffer<float>& buffer, int start, int count)
{
	for (int channel = 0; channel < buffer.getNumChannels(); ++channel) {
		auto* samples = buffer.getWritePointer(channel, start);

		for (int sample = 0; sample < count; ++sample)
			samples[sample] += (random.nextFloat() - random.nextFloat()) * LEAST_SIGNIFICANT_BIT_16;
	}
}
