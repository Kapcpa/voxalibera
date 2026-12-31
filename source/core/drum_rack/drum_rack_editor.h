#pragma once

#include "core/drum_rack/kit_panning.h"
#include "core/editors.h"

class DrumRackEditor
{
public:
	static constexpr float MAX_TUNE = 24.0f;
	static constexpr int CHOKE_GROUPS = 8;

	DrumRackEditor(Project& project, EditHistory& edits, TrackEditor& tracks);

	juce::String next_default_name() const;
	TrackId add_rack(const juce::String& name, std::int64_t start);
	TrackId add_sound(Edit& edit, TrackId rack, const juce::String& name, const juce::String& file);
	void set_file(TrackId sound, const juce::String& file);
	void set_tune(TrackId sound, float tune);
	void set_decay(TrackId sound, float decay);
	void set_choke_group(TrackId sound, int group);
	void pan_kit(TrackId rack, KitView view);

private:
	void change_sample(TrackId sound, const juce::String& action_name, const juce::String& merge_key, const std::function<void(DrumSample&)>& change);

	Project& project;
	EditHistory& edits;
	TrackEditor& tracks;
};
