#include "ui/drum_rack/drum_rack_view.h"

#include "core/drum_rack/sample_import.h"
#include "core/media/audio_import.h"
#include "ui/theme.h"

#include <algorithm>

namespace
{
	constexpr auto NO_RACK_TEXT = "Select a drum rack, or add one with Ctrl+T";
	constexpr auto NO_SOUNDS_TEXT = "Drop samples here";
	constexpr float HINT_FONT_SIZE = 13.0f;
	constexpr float TITLE_FONT_SIZE = 14.0f;
	constexpr int HEADER_HEIGHT = 34;
	constexpr int HEADER_PADDING = 5;
	constexpr int ADD_BUTTON_MARGIN = 4;
	constexpr int PAN_BUTTON_WIDTH = 90;
}

DrumRackView::DrumRackView(AppContext& context) : context(context), pattern_bar(context), controls(context), step_controls(context)
{
	title.setFont(juce::FontOptions(TITLE_FONT_SIZE, juce::Font::bold));
	title.setInterceptsMouseClicks(false, false);

	for (auto* button : {&add_button, &pan_button}) {
		button->setWantsKeyboardFocus(false);
		button->setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
		button->setColour(juce::TextButton::textColourOffId, theme::DIM_TEXT.brighter(0.5f));
		list.addAndMakeVisible(*button);
	}

	pan_button.setTooltip("Starting pan positions for the whole kit");
	pan_button.onClick = [this] { show_pan_menu(); };
	add_button.onClick = [this] { choose_files(); };
	pattern_bar.on_show = [this](PatternId id) {
		shown_pattern = id;
		refresh();
	};
	pattern_bar.on_mode_changed = [this] { refresh(); };
	viewport.setViewedComponent(&list, false);
	viewport.setScrollBarsShown(true, false);

	addAndMakeVisible(title);
	addChildComponent(pattern_bar);
	addAndMakeVisible(viewport);
	addChildComponent(controls);
	addChildComponent(step_controls);
}

const Track* DrumRackView::find_rack() const
{
	const auto& project = std::as_const(context.project);
	const auto is_rack = [](const Track* track) { return track != nullptr && track->kind == TrackKind::drum_rack; };

	if (!context.selection.clips.empty())
		if (const auto* clip = project.find_pattern_clip(context.selection.clips.front()))
			return project.find_track_of(clip->pattern);

	if (!context.selection.tracks.empty()) {
		const auto selected = context.selection.tracks.front();

		if (const auto* rack = project.find_rack_of(selected))
			return rack;

		if (const auto* track = project.find_track(selected); is_rack(track))
			return track;
	}

	if (const auto* track = project.find_track(shown_rack); is_rack(track))
		return track;

	const auto first = std::ranges::find(project.tracks, TrackKind::drum_rack, &Track::kind);
	return first == project.tracks.end() ? nullptr : &*first;
}

const Pattern* DrumRackView::find_pattern(const Track& rack) const
{
	const auto shown = std::ranges::find(rack.patterns, shown_pattern, &Pattern::id);

	if (shown != rack.patterns.end())
		return &*shown;

	return rack.patterns.empty() ? nullptr : &rack.patterns.front();
}

const Track* DrumRackView::find_sound(const Track& rack) const
{
	const auto selected = std::ranges::find_if(rack.sounds, [this](const Track& sound) { return context.selection.contains(sound.id); });

	if (selected != rack.sounds.end())
		return &*selected;

	const auto shown = std::ranges::find(rack.sounds, shown_sound, &Track::id);

	if (shown != rack.sounds.end())
		return &*shown;

	return rack.sounds.empty() ? nullptr : &rack.sounds.front();
}

void DrumRackView::follow_selected_clip()
{
	if (context.selection.clips.empty() || !context.selection.steps.empty())
		return;

	if (const auto* clip = std::as_const(context.project).find_pattern_clip(context.selection.clips.front()))
		shown_pattern = clip->pattern;
}

void DrumRackView::show_playing_step()
{
	const auto* rack = std::as_const(context.project).find_track(shown_rack);
	const auto& transport = context.engine.transport;
	std::optional<std::int64_t> position;

	if (rack != nullptr && transport.is_playing())
		position = playing_position(*rack, shown_pattern, samples_to_ticks(transport.position(), context.project.tempo, context.engine.sample_rate.load()));

	for (const auto& [id, row] : rows)
		row->show_playing(position);
}

void DrumRackView::update()
{
	if (!isVisible()) {
		shown_project_revision = -1;
		return;
	}

	if (context.project.revision != shown_project_revision || context.selection.revision != shown_selection_revision) {
		if (context.selection.revision != shown_selection_revision)
			follow_selected_clip();

		shown_project_revision = context.project.revision;
		shown_selection_revision = context.selection.revision;
		refresh();
	}

	show_playing_step();
}

void DrumRackView::refresh()
{
	const auto* rack = find_rack();
	shown_rack = rack != nullptr ? rack->id : TrackId{};
	title.setText(rack != nullptr ? rack->name : juce::String(), juce::dontSendNotification);
	viewport.setVisible(rack != nullptr);
	pattern_bar.setVisible(rack != nullptr);
	const auto* sound = rack != nullptr ? find_sound(*rack) : nullptr;
	shown_sound = sound != nullptr ? sound->id : TrackId{};
	const auto shows_steps = rack != nullptr && !context.selection.steps.empty() && std::as_const(context.project).find_track_of(context.selection.steps.front().pattern) == rack;
	controls.show(shows_steps ? nullptr : sound);
	step_controls.setVisible(shows_steps);

	if (shows_steps)
		step_controls.show(*rack);

	if (rack != nullptr) {
		const auto* pattern = find_pattern(*rack);
		shown_pattern = pattern != nullptr ? pattern->id : PatternId{};
		pattern_bar.show(*rack, shown_pattern);
		sync_rows(*rack);
	} else {
		rows.clear();
	}

	resized();
	repaint();
}

void DrumRackView::sync_rows(const Track& rack)
{
	std::erase_if(rows, [&](const auto& entry) { return std::ranges::find(rack.sounds, entry.first, &Track::id) == rack.sounds.end(); });

	for (const auto& sound : rack.sounds) {
		auto& row = rows[sound.id];

		if (row == nullptr) {
			row = std::make_unique<SoundRow>(context, sound.id);
			list.addAndMakeVisible(*row);
		}

		row->show(sound, std::as_const(context.project).find_pattern(shown_pattern), pattern_bar.step_mode(), context.selection.contains(sound.id));
	}
}

void DrumRackView::layout_rows()
{
	const auto* rack = std::as_const(context.project).find_track(shown_rack);

	if (rack == nullptr)
		return;

	const auto rows_height = (int) rack->sounds.size() * SoundRow::HEIGHT;
	list.setSize(viewport.getMaximumVisibleWidth(), rows_height + SoundRow::HEIGHT + 2 * ADD_BUTTON_MARGIN);
	add_button.setBounds(juce::Rectangle<int>(0, rows_height, SoundRow::NAME_WIDTH, SoundRow::HEIGHT + 2 * ADD_BUTTON_MARGIN).reduced(ADD_BUTTON_MARGIN));
	pan_button.setBounds(add_button.getBounds().withX(add_button.getRight() + 2 * ADD_BUTTON_MARGIN).withWidth(PAN_BUTTON_WIDTH));
	pan_button.setVisible(!rack->sounds.empty());

	for (size_t position = 0; position < rack->sounds.size(); ++position)
		if (const auto row = rows.find(rack->sounds[position].id); row != rows.end())
			row->second->setBounds(0, (int) position * SoundRow::HEIGHT, list.getWidth(), SoundRow::HEIGHT);
}

void DrumRackView::add_files(const juce::StringArray& paths)
{
	if (!shown_rack.is_valid())
		return;

	if (const auto unreadable = import_samples(context, shown_rack, paths); !unreadable.isEmpty() && on_unreadable_files)
		on_unreadable_files(unreadable);
}

void DrumRackView::replace(TrackId sound, const juce::File& file)
{
	if (!replace_sample(context, sound, file) && on_unreadable_files)
		on_unreadable_files({file.getFileName()});
}

void DrumRackView::choose_files()
{
	file_chooser = std::make_unique<juce::FileChooser>("Add Sounds", juce::File::getSpecialLocation(juce::File::userHomeDirectory), importable_audio_wildcard());

	file_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [this](const juce::FileChooser& chooser) {
		juce::StringArray paths;

		for (const auto& file : chooser.getResults())
			paths.add(file.getFullPathName());

		if (!paths.isEmpty())
			add_files(paths);
	});
}

void DrumRackView::show_pan_menu()
{
	juce::PopupMenu menu;
	const auto add = [&](const juce::String& name, KitView view) { menu.addItem(name, [this, view, rack = shown_rack] { context.drums.pan_kit(rack, view); }); };
	add("Drummer's view (hi-hat left)", KitView::drummer);
	add("Audience's view (hi-hat right)", KitView::audience);
	add("All in the center", KitView::center);
	menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(pan_button));
}

bool DrumRackView::isInterestedInFileDrag(const juce::StringArray& files)
{
	return shown_rack.is_valid() && std::ranges::any_of(files, [](const auto& path) { return is_importable_audio(juce::File(path)); });
}

TrackId DrumRackView::sound_under(int x, int y) const
{
	const auto position = list.getLocalPoint(this, juce::Point(x, y));

	if (!viewport.isVisible() || !viewport.getBounds().contains(x, y) || position.x >= SoundRow::NAME_WIDTH)
		return {};

	for (const auto& [id, row] : rows)
		if (row->getBounds().contains(position))
			return id;

	return {};
}

void DrumRackView::show_drop(bool dragging, TrackId target)
{
	files_dragged = dragging && !target.is_valid();

	for (const auto& [id, row] : rows)
		row->show_drop_target(id == target);

	repaint();
}

void DrumRackView::fileDragMove(const juce::StringArray& files, int x, int y)
{
	show_drop(true, files.size() == 1 ? sound_under(x, y) : TrackId{});
}

void DrumRackView::fileDragExit(const juce::StringArray&)
{
	show_drop(false, {});
}

void DrumRackView::filesDropped(const juce::StringArray& files, int x, int y)
{
	const auto target = files.size() == 1 ? sound_under(x, y) : TrackId{};
	show_drop(false, {});

	if (target.is_valid())
		replace(target, juce::File(files[0]));
	else
		add_files(files);
}

void DrumRackView::paint(juce::Graphics& graphics)
{
	graphics.fillAll(theme::WINDOW_BACKGROUND);
	graphics.setColour(theme::PANEL_BORDER);
	graphics.drawHorizontalLine(0, 0.0f, (float) getWidth());

	if (files_dragged) {
		graphics.setColour(theme::DROP_TARGET);
		graphics.fillRect(getLocalBounds());
	}

	if (!rows.empty())
		return;

	graphics.setColour(theme::DIM_TEXT);
	graphics.setFont(juce::FontOptions(HINT_FONT_SIZE, juce::Font::bold));
	graphics.drawText(shown_rack.is_valid() ? NO_SOUNDS_TEXT : NO_RACK_TEXT, getLocalBounds(), juce::Justification::centred, false);
}

void DrumRackView::resized()
{
	auto area = getLocalBounds().withTrimmedTop(1);
	auto header = area.removeFromTop(HEADER_HEIGHT).reduced(HEADER_PADDING);

	if (controls.isVisible() || step_controls.isVisible()) {
		const auto side = area.removeFromRight(SoundControls::WIDTH);
		controls.setBounds(side);
		step_controls.setBounds(side);
	}

	title.setBounds(header.removeFromLeft(SoundRow::NAME_WIDTH - HEADER_PADDING));
	pattern_bar.setBounds(header);

	viewport.setBounds(area);
	layout_rows();
}
