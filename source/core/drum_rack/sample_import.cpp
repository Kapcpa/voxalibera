#include "core/drum_rack/sample_import.h"

#include "core/app_context.h"
#include "core/media/audio_import.h"
#include "engine/audio_file.h"

namespace
{
	constexpr int MAX_CHANNELS = 2;

	juce::String copy_sample(AppContext& context, const juce::File& file)
	{
		auto& project = context.project;
		const auto reader = open_audio(file);

		if (reader == nullptr || (int) reader->numChannels > MAX_CHANNELS || reader->lengthInSamples <= 0)
			return {};

		const auto relative = copy_audio_into_project(project, file, *reader);

		if (relative.isEmpty())
			return {};

		const auto copy = project.folder.getChildFile(relative);

		if (AudioFile::open(copy) != nullptr) {
			context.peak_builder.request(project.folder, relative);
			return relative;
		}

		copy.deleteFile();
		return {};
	}
}

juce::StringArray import_samples(AppContext& context, TrackId rack, const juce::StringArray& paths)
{
	juce::StringArray unreadable;
	TrackId last_added;
	auto edit = context.edits.begin(paths.size() == 1 ? "Add Sound" : "Add Sounds");

	for (const auto& path : paths) {
		const juce::File file(path);
		const auto sample = copy_sample(context, file);
		const auto sound = sample.isEmpty() ? TrackId{} : context.drums.add_sound(edit, rack, file.getFileNameWithoutExtension(), sample);

		if (sound.is_valid())
			last_added = sound;
		else
			unreadable.add(file.getFileName());
	}

	edit.commit();

	if (last_added.is_valid())
		context.selection.select_only(last_added);

	return unreadable;
}

bool replace_sample(AppContext& context, TrackId sound, const juce::File& file)
{
	const auto sample = copy_sample(context, file);

	if (sample.isEmpty())
		return false;

	context.drums.set_file(sound, sample);
	return true;
}
