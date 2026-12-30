#pragma once

#include "core/app_context.h"
#include "ui/mixer/fold_button.h"
#include "ui/mixer/mixer_strip.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>

class MixerView : public juce::Component
{
public:
	explicit MixerView(AppContext& context);

	void update();
	void paint(juce::Graphics& graphics) override;
	void resized() override;

	std::function<void(TrackId)> on_show_plugins;
	std::function<void(TrackId)> on_show_automation;

private:
	void connect(MixerStrip& strip);
	void sync_strips();
	void sync_fold_buttons();
	void layout_strips();
	std::vector<const Track*> shown_tracks() const;
	LevelMeter* meter_for(TrackId id);

	AppContext& context;
	MixerStrip master;
	juce::Viewport viewport;
	juce::Component strip_row;
	std::map<TrackId, std::unique_ptr<MixerStrip>> strips;
	std::map<TrackId, std::unique_ptr<FoldButton>> fold_buttons;
	int shown_project_revision = -1;
	int shown_selection_revision = -1;
};
