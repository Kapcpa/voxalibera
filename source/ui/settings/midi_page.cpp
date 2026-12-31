#include "ui/settings/midi_page.h"

#include "ui/theme.h"

MidiPage::MidiPage(AppContext& context) : context(context)
{
	addAndMakeVisible(title);
	addChildComponent(empty_message);
}

void MidiPage::update()
{
	if (shown_revision != context.midi.revision())
		rebuild_rows();

	for (const auto& row : rows)
		row->activity.show(context.midi.is_active({TrackMidiInput::Kind::device, row->enabled.getButtonText()}));
}

void MidiPage::rebuild_rows()
{
	shown_revision = context.midi.revision();
	const auto& devices = context.midi.connected();
	rows.resize(devices.size());

	for (size_t index = 0; index < devices.size(); ++index) {
		auto& row = rows[index];

		if (row == nullptr) {
			row = std::make_unique<DeviceRow>();
			row->enabled.onClick = [this, toggle = &row->enabled] { context.midi.set_enabled(toggle->getButtonText(), toggle->getToggleState()); };
			row->problem.setColour(juce::Label::textColourId, theme::DIM_TEXT);
			addAndMakeVisible(row->activity);
			addAndMakeVisible(row->enabled);
			addAndMakeVisible(row->problem);
		}

		const auto& device = devices[index];
		row->enabled.setButtonText(device.name);
		row->enabled.setToggleState(device.enabled, juce::dontSendNotification);
		row->problem.setText(device.enabled && !device.open ? "Could not be opened" : "", juce::dontSendNotification);
	}

	empty_message.setVisible(devices.empty());
	resized();
}

void MidiPage::resized()
{
	using namespace settings_layout;
	auto area = getLocalBounds();
	title.setBounds(area.removeFromTop(SECTION_LABEL_HEIGHT));
	area.removeFromTop(ROW_GAP);
	empty_message.setBounds(area.withHeight(ROW_HEIGHT));

	for (const auto& row : rows) {
		auto line = area.removeFromTop(ROW_HEIGHT);
		row->activity.setBounds(line.removeFromLeft(ROW_HEIGHT));
		row->enabled.setBounds(line.removeFromLeft(FIELD_WIDTH));
		row->problem.setBounds(line);
		area.removeFromTop(ROW_GAP);
	}
}
