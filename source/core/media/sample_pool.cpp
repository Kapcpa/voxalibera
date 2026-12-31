#include "core/media/sample_pool.h"

#include "engine/files/audio_file.h"

namespace
{
	constexpr int MAX_CHANNELS = 2;

	std::shared_ptr<const SampleData> load(const juce::File& file)
	{
		const auto audio_file = AudioFile::open(file);

		if (audio_file == nullptr || audio_file->length() <= 0 || audio_file->channels() > MAX_CHANNELS)
			return nullptr;

		juce::AudioBuffer<float> audio(audio_file->channels(), (int) audio_file->length());
		audio_file->read(audio.getArrayOfWritePointers(), 0, audio.getNumSamples());
		return std::make_shared<const SampleData>(audio, audio_file->sample_rate());
	}
}

std::shared_ptr<const SampleData> SamplePool::get(const juce::File& file)
{
	auto& entry = samples[file.getFullPathName()];

	if (entry == nullptr)
		entry = load(file);

	return entry;
}

void SamplePool::forget_unused()
{
	std::erase_if(samples, [](const auto& entry) { return entry.second.use_count() <= 1; });
}
