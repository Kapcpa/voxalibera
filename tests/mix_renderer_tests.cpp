#include "engine/playback/levels.h"
#include "engine/playback/mix_renderer.h"
#include "engine/plugins/plugin_chain.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>

namespace
{
	constexpr double SAMPLE_RATE = 48000.0;
	constexpr int FILE_LENGTH = 1000;

	juce::File write_ramp_file()
	{
		const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("voxalibera-ramp", ".wav");
		std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
		auto writer = juce::WavAudioFormat().createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(SAMPLE_RATE).withNumChannels(1).withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));

		juce::AudioBuffer<float> ramp(1, FILE_LENGTH);

		for (int sample = 0; sample < FILE_LENGTH; ++sample)
			ramp.setSample(0, sample, (float) sample / FILE_LENGTH);

		writer->writeFromAudioSampleBuffer(ramp, 0, FILE_LENGTH);
		return file;
	}

	bool near(float value, float expected)
	{
		return std::abs(value - expected) < 0.0001f;
	}
}

TEST_CASE("a clip plays the right part of its file at the right place and level")
{
	const auto file = write_ramp_file();

	TrackPlayback track;
	track.channels = 1;
	track.gains = {0.5f, 1.0f};
	track.clips.push_back({AudioFile::open(file), 100, 500, 200.0, 1.0f, nullptr});

	EngineSnapshot snapshot;
	snapshot.tracks.push_back(track);

	std::vector<float> left(256), right(256);
	float* outputs[]{left.data(), right.data()};
	MixRenderer renderer;
	renderer.render(snapshot, {}, outputs, 2, 256, {.playing = true, .start = 0});

	CHECK(near(left[99], 0.0f));
	CHECK(near(left[100], 0.5f * 200.0f / FILE_LENGTH));
	CHECK(near(right[100], 200.0f / FILE_LENGTH));
	CHECK(near(right[255], 355.0f / FILE_LENGTH));

	file.deleteFile();
}

TEST_CASE("clip fades shape the start and end of a clip across blocks")
{
	const auto file = write_ramp_file();
	constexpr int FADE = 100;
	constexpr int BLOCK = 64;

	TrackPlayback track;
	track.channels = 1;
	track.gains = {1.0f, 1.0f};
	track.clips.push_back({AudioFile::open(file), 0, FILE_LENGTH, 0.0, 0.5f, nullptr, FADE, FADE});

	EngineSnapshot snapshot;
	snapshot.tracks.push_back(track);

	MixRenderer renderer;
	std::vector<float> left(FILE_LENGTH), right(FILE_LENGTH);

	for (int start = 0; start < FILE_LENGTH; start += BLOCK) {
		const auto count = std::min(BLOCK, FILE_LENGTH - start);
		float* outputs[]{left.data() + start, right.data() + start};
		renderer.render(snapshot, {}, outputs, 2, count, {.playing = true, .start = start});
	}

	const auto expected = [](int sample, float fade) { return 0.5f * (float) sample / FILE_LENGTH * fade; };

	CHECK(near(left[0], 0.0f));
	CHECK(near(left[50], expected(50, fade_gain(0.5f))));
	CHECK(near(left[BLOCK], expected(BLOCK, fade_gain((float) BLOCK / FADE))));
	CHECK(near(left[FADE], expected(FADE, 1.0f)));
	CHECK(near(left[500], expected(500, 1.0f)));
	CHECK(near(left[FILE_LENGTH - 1 - 50], expected(FILE_LENGTH - 1 - 50, fade_gain(0.5f))));
	CHECK(near(left[FILE_LENGTH - 1], 0.0f));

	file.deleteFile();
}

TEST_CASE("nothing plays from clips while the transport is stopped")
{
	const auto file = write_ramp_file();

	TrackPlayback track;
	track.clips.push_back({AudioFile::open(file), 0, FILE_LENGTH, 0.0, 1.0f, nullptr});

	EngineSnapshot snapshot;
	snapshot.tracks.push_back(track);

	std::vector<float> left(64, 1.0f), right(64, 1.0f);
	float* outputs[]{left.data(), right.data()};
	MixRenderer().render(snapshot, {}, outputs, 2, 64, {.playing = false, .start = 500});

	CHECK(near(left[63], 0.0f));
	CHECK(near(right[63], 0.0f));
	file.deleteFile();
}

TEST_CASE("a clip at another sample rate is resampled to the device")
{
	const auto file = write_ramp_file();
	const auto step = SAMPLE_RATE / 44100.0;

	TrackPlayback track;
	track.channels = 1;
	track.gains = {1.0f, 1.0f};
	track.clips.push_back({AudioFile::open(file), 0, 900, 0.0, 1.0f, std::make_shared<const ResamplingKernel>(step)});

	EngineSnapshot snapshot;
	snapshot.tracks.push_back(track);

	std::vector<float> left(1024), right(1024);
	float* outputs[]{left.data(), right.data()};
	MixRenderer().render(snapshot, {}, outputs, 2, 1024, {.playing = true, .start = 0});

	CHECK(std::abs(right[400] - (float) (400.0 * step / FILE_LENGTH)) < 0.005f);
	CHECK(std::abs(right[800] - (float) (800.0 * step / FILE_LENGTH)) < 0.005f);
	CHECK(near(right[950], 0.0f));
	file.deleteFile();
}

namespace
{
	class DelayProcessor : public PluginProcessor
	{
	public:
		explicit DelayProcessor(int latency) : latency(latency), history((size_t) latency) {}

		void prepare(const PluginProcessContext&) override {}

		void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead&) override
		{
			auto* samples = buffer.getWritePointer(0);

			for (int index = 0; index < sample_count; ++index) {
				std::swap(samples[index], history[next]);
				next = (next + 1) % history.size();
			}

			buffer.copyFrom(1, 0, buffer, 0, 0, sample_count);
		}

		int latency_samples() const override { return latency; }

	private:
		int latency;
		std::vector<float> history;
		size_t next = 0;
	};

	constexpr int PLUGIN_LATENCY = 32;

	std::vector<float> render_through_delay(const juce::File& file, bool bypass)
	{
		TrackPlayback track;
		track.channels = 1;
		track.gains = {1.0f, 1.0f};
		track.clips.push_back({AudioFile::open(file), 100, 500, 200.0, 1.0f, nullptr});
		track.plugins = std::make_shared<PluginChain>(std::vector<PluginChain::Slot>{{std::make_shared<DelayProcessor>(PLUGIN_LATENCY), bypass}});

		EngineSnapshot snapshot;
		snapshot.tracks.push_back(track);

		std::vector<float> left(256), right(256);
		float* outputs[]{left.data(), right.data()};
		MixRenderer().render(snapshot, {}, outputs, 2, 256, {.playing = true, .start = 0});
		return right;
	}
}

TEST_CASE("clips on a track with plugin latency are read ahead so they still play on time")
{
	const auto file = write_ramp_file();
	const auto output = render_through_delay(file, false);

	CHECK(near(output[99], 0.0f));
	CHECK(near(output[100], 200.0f / FILE_LENGTH));
	CHECK(near(output[255], 355.0f / FILE_LENGTH));
	file.deleteFile();
}

TEST_CASE("a track with plugin latency reads the loop start before the playhead wraps")
{
	const auto file = write_ramp_file();

	TrackPlayback track;
	track.channels = 1;
	track.gains = {1.0f, 1.0f};
	track.clips.push_back({AudioFile::open(file), 0, FILE_LENGTH, 0.0, 1.0f, nullptr});
	track.plugins = std::make_shared<PluginChain>(std::vector<PluginChain::Slot>{{std::make_shared<DelayProcessor>(PLUGIN_LATENCY), false}});

	EngineSnapshot snapshot;
	snapshot.tracks.push_back(track);

	std::vector<float> left(PLUGIN_LATENCY * 2), right(PLUGIN_LATENCY * 2);
	float* outputs[]{left.data(), right.data()};
	Transport::Block block{.playing = true, .start = 500 - PLUGIN_LATENCY * 2, .length = PLUGIN_LATENCY * 2, .loop = {true, 100, 500}};
	MixRenderer renderer;
	renderer.render(snapshot, {}, outputs, 2, PLUGIN_LATENCY * 2, block);

	block.start = 100;
	renderer.render(snapshot, {}, outputs, 2, PLUGIN_LATENCY, block);

	CHECK(near(right[0], 100.0f / FILE_LENGTH));
	CHECK(near(right[PLUGIN_LATENCY - 1], (100.0f + PLUGIN_LATENCY - 1) / FILE_LENGTH));
	file.deleteFile();
}

TEST_CASE("clips are read ahead by the master chain's latency so the mix still plays on time")
{
	const auto file = write_ramp_file();

	TrackPlayback track;
	track.channels = 1;
	track.gains = {1.0f, 1.0f};
	track.clips.push_back({AudioFile::open(file), 100, 500, 200.0, 1.0f, nullptr});

	EngineSnapshot snapshot;
	snapshot.tracks.push_back(track);
	snapshot.master_plugins = std::make_shared<PluginChain>(std::vector<PluginChain::Slot>{{std::make_shared<DelayProcessor>(PLUGIN_LATENCY), false}});

	std::vector<float> left(256), right(256);
	float* outputs[]{left.data(), right.data()};
	MixRenderer().render(snapshot, {}, outputs, 2, 256, {.playing = true, .start = 0});

	CHECK(near(right[99], 0.0f));
	CHECK(near(right[100], 200.0f / FILE_LENGTH));
	CHECK(near(right[255], 355.0f / FILE_LENGTH));
	file.deleteFile();
}

TEST_CASE("a bypassed plugin's latency is not compensated")
{
	const auto file = write_ramp_file();
	const auto output = render_through_delay(file, true);

	CHECK(near(output[100], 200.0f / FILE_LENGTH));
	file.deleteFile();
}

TEST_CASE("a dry track and its send through a latent bus arrive together across blocks")
{
	const auto file = write_ramp_file();
	constexpr int BLOCK = 48;
	constexpr int LENGTH = 480;
	constexpr float SEND_GAIN = 0.25f;

	TrackPlayback track;
	track.channels = 1;
	track.gains = {1.0f, 0.5f};
	track.clips.push_back({AudioFile::open(file), 100, 300, 200.0, 1.0f, nullptr});
	track.latency_after = PLUGIN_LATENCY;
	track.routes = {{RoutePlayback::TO_MASTER, 1.0f, false, std::make_shared<DelayLine>(PLUGIN_LATENCY)}, {0, SEND_GAIN, true, nullptr}};

	BusPlayback bus;
	bus.track.channels = 2;
	bus.track.gains = {1.0f, 1.0f};
	bus.track.plugins = std::make_shared<PluginChain>(std::vector<PluginChain::Slot>{{std::make_shared<DelayProcessor>(PLUGIN_LATENCY), false}});
	bus.input = std::make_shared<juce::AudioBuffer<float>>(2, MixRenderer::CHUNK_SAMPLES);

	EngineSnapshot snapshot;
	snapshot.tracks.push_back(track);
	snapshot.buses.push_back(bus);

	MixRenderer renderer;
	std::vector<float> left(LENGTH), right(LENGTH);

	for (int start = 0; start < LENGTH; start += BLOCK) {
		float* outputs[]{left.data() + start, right.data() + start};
		renderer.render(snapshot, {}, outputs, 2, BLOCK, {.playing = true, .start = start});
	}

	for (const auto sample : {100, 250, 399}) {
		const auto source = (float) (sample + 100) / FILE_LENGTH;
		CHECK(near(left[(size_t) sample], source * (1.0f + SEND_GAIN)));
		CHECK(near(right[(size_t) sample], source * (0.5f + SEND_GAIN)));
	}

	CHECK(near(left[99], 0.0f));
	CHECK(near(left[400], 0.0f));
	file.deleteFile();
}

namespace
{
	class RingingProcessor : public PluginProcessor
	{
	public:
		void prepare(const PluginProcessContext&) override {}

		void process(juce::AudioBuffer<float>& buffer, int sample_count, const PluginPlayhead&) override
		{
			for (int channel = 0; channel < buffer.getNumChannels(); ++channel) {
				auto* samples = buffer.getWritePointer(channel);

				for (int index = 0; index < sample_count; ++index)
					samples[index] = state[(size_t) channel] = samples[index] + DECAY * state[(size_t) channel];
			}
		}

	private:
		static constexpr float DECAY = 0.99f;
		std::array<float, 2> state{};
	};
}

TEST_CASE("a chain keeps ringing after its input stops even when the plugin reports no tail")
{
	constexpr int BLOCK = 64;
	constexpr int SILENT_BLOCKS = 10;

	PluginChain chain({{std::make_shared<RingingProcessor>(), false}});
	juce::AudioBuffer<float> buffer(2, BLOCK);

	buffer.clear();
	buffer.setSample(0, 0, 1.0f);
	chain.process(buffer, BLOCK, {});

	for (int block = 0; block < SILENT_BLOCKS; ++block) {
		buffer.clear();
		chain.process(buffer, BLOCK, {});
	}

	CHECK(buffer.getMagnitude(0, BLOCK) > 0.001f);
}
