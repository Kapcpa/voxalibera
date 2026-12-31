#include "core/media/audio_import.h"

#include "core/app_context.h"
#include "core/media/project_folders.h"

namespace
{
	constexpr int BITS_PER_SAMPLE = 24;
	constexpr auto WAV_EXTENSION = ".wav";

	bool convert_to_wav(juce::AudioFormatReader& reader, const juce::File& target)
	{
		std::unique_ptr<juce::OutputStream> stream = target.createOutputStream();

		if (stream == nullptr)
			return false;

		const auto options = juce::AudioFormatWriterOptions().withSampleRate(reader.sampleRate).withNumChannels((int) reader.numChannels).withBitsPerSample(BITS_PER_SAMPLE);
		auto writer = juce::WavAudioFormat().createWriterFor(stream, options);
		return writer != nullptr && writer->writeFromAudioReader(reader, 0, -1);
	}

	bool place_in_project(const juce::File& source, juce::AudioFormatReader& reader, const juce::File& target)
	{
		if (source.hasFileExtension(WAV_EXTENSION))
			return source.copyFileTo(target);

		return convert_to_wav(reader, target);
	}
}

juce::String importable_audio_wildcard()
{
	juce::AudioFormatManager formats;
	formats.registerBasicFormats();
	return formats.getWildcardForAllFormats();
}

bool is_importable_audio(const juce::File& file)
{
	juce::AudioFormatManager formats;
	formats.registerBasicFormats();
	return file.existsAsFile() && formats.findFormatForFileExtension(file.getFileExtension()) != nullptr;
}

std::unique_ptr<juce::AudioFormatReader> open_audio(const juce::File& file)
{
	juce::AudioFormatManager formats;
	formats.registerBasicFormats();
	return std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(file));
}

juce::String copy_audio_into_project(Project& project, const juce::File& file, juce::AudioFormatReader& reader)
{
	if (project.folder == juce::File())
		project.folder = new_unsaved_project_folder();

	const auto target = project.folder.getChildFile(AUDIO_FOLDER).getNonexistentChildFile(file.getFileNameWithoutExtension(), WAV_EXTENSION);

	if (place_in_project(file, reader, target) && open_audio(target) != nullptr)
		return relative_media_path(project.folder, target);

	target.deleteFile();
	return {};
}

bool import_audio_file(AppContext& context, const juce::File& file, ImportPlace import_place)
{
	auto& project = context.project;
	const auto source_reader = open_audio(file);
	const auto imported = source_reader != nullptr ? copy_audio_into_project(project, file, *source_reader) : juce::String();

	if (imported.isEmpty())
		return false;

	const auto reader = open_audio(project.folder.getChildFile(imported));
	const auto timeline = timeline_rate(project, context.engine.sample_rate.load());

	if (project.sample_rate <= 0.0)
		project.sample_rate = timeline;

	Clip clip;
	clip.file = imported;
	clip.length = convert_samples(reader->lengthInSamples, reader->sampleRate, timeline);
	clip.source_length = clip.length;
	clip.start = import_place.start;

	const auto channels = reader->numChannels == 1 ? TrackChannels::mono : TrackChannels::stereo;
	auto edit = context.edits.begin("Import");

	TrackId track;
	if (import_place.track && project.is_audio_track(*import_place.track)) {
		track = *import_place.track;
	} else {
		track = context.tracks.add(edit, {file.getFileNameWithoutExtension(), channels, TrackInput{TrackInput::NONE}});
	}

	edit.add_clip(track, clip);

	context.peak_builder.request(project.folder, clip.file);
	return true;
}
