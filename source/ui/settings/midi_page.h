#pragma once

#include "core/app_context.h"
#include "ui/settings/settings_widgets.h"
#include "ui/widgets/activity_dot.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

class MidiPage : public SettingsPage
{
public:
	explicit MidiPage(AppContext& context);

	void update() override;
	void resized() override;

private:
	struct DeviceRow
	{
		ActivityDot activity;
		juce::ToggleButton enabled;
		juce::Label problem;
	};

	void rebuild_rows();

	AppContext& context;
	int shown_revision = -1;
	SectionLabel title{"MIDI inputs"};
	juce::Label empty_message{{}, "No MIDI devices connected. Plug in a keyboard and it shows up here."};
	std::vector<std::unique_ptr<DeviceRow>> rows;
};
