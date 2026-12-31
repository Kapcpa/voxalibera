#include "app/main_window.h"

#include "app/commands.h"
#include "core/media/audio_import.h"
#include "ui/theme.h"

#include <algorithm>

namespace
{
	juce::String describe_deletion(const Selection& selection, const Project& project)
	{
		if (!selection.steps.empty())
			return selection.steps.size() == 1 ? "Delete Step" : "Delete Steps";

		if (selection.plugin.is_valid())
			return "Delete Effect";

		if (!selection.clips.empty())
			return selection.clips.size() == 1 ? "Delete Clip" : "Delete Clips";

		if (!selection.tracks.empty() && project.find_rack_of(selection.tracks.front()) != nullptr)
			return selection.tracks.size() == 1 ? "Delete Sound" : "Delete Sounds";

		if (!selection.tracks.empty())
			return selection.tracks.size() == 1 ? "Delete Track" : "Delete Tracks";

		return "Delete";
	}

	Grid with_toggled(Grid grid, bool Grid::* flag)
	{
		grid.*flag = !(grid.*flag);
		return grid;
	}

	constexpr int FRAMES_PER_SECOND = 30;
	constexpr int MIN_WIDTH = 1000;
	constexpr int MIN_HEIGHT = 700;
	constexpr int MAX_SIZE = 10000;
	const juce::String UNSAVED_MARK = juce::String::fromUTF8(" \xe2\x80\xa2");
	constexpr auto ABOUT_TEXT = "Open-source DAW for Linux.\nCopyright (C) 2026 Kapcpa, AGPL-3.0-or-later.\nhttps://github.com/Kapcpa/voxalibera";
}

WindowContent::WindowContent(juce::MenuBarModel& menu, MainView& main_view, ModalOverlay& overlay) : menu_bar(&menu), main_view(main_view), overlay(overlay)
{
	addAndMakeVisible(menu_bar);
	addAndMakeVisible(main_view);
	addChildComponent(overlay);
	setSize(main_view.getWidth(), main_view.getHeight() + getLookAndFeel().getDefaultMenuBarHeight());
}

void WindowContent::resized()
{
	auto area = getLocalBounds();
	overlay.setBounds(area);
	menu_bar.setBounds(area.removeFromTop(getLookAndFeel().getDefaultMenuBarHeight()));
	main_view.setBounds(area);
}

MainWindow::MainWindow(const juce::String& name, AppContext& context) : DocumentWindow(name, theme::WINDOW_BACKGROUND, allButtons), context(context), main_view(context), settings_view(context), track_dialog(context), plugin_browser(context), export_dialog(context)
{
	actions = {
		{command::NEW_PROJECT, [this] { project_dialogs.new_project(); }},
		{command::OPEN_PROJECT, [this] { project_dialogs.open_project(); }},
		{command::SAVE_PROJECT, [this] { project_dialogs.save(); }},
		{command::SAVE_PROJECT_AS, [this] { project_dialogs.save_as(); }},
		{command::QUIT, [this] { request_quit(); }},
		{command::CLEAN_UP_PROJECT, [this] { project_dialogs.clean_up(); }},
		{command::IMPORT_FILE, [this] { import_file(); }},
		{command::EXPORT_MIX, [this] { show_export_dialog(); }},
		{command::COPY, [this] { this->context.clipboard.copy(this->context.selection, this->context.project, this->context.engine.sample_rate.load()); }},
		{command::PASTE, [this] {
			 this->context.clips.paste_clips(this->context.clipboard, this->context.engine.transport.position(), this->context.engine.sample_rate.load());
		 }},
		{command::DUPLICATE, [this] { this->context.clips.duplicate_selected(this->context.engine.sample_rate.load()); }},
		{command::CUT, [this] {
			 this->context.clipboard.copy(this->context.selection, this->context.project, this->context.engine.sample_rate.load());
			 this->context.clips.remove_selected();
		 }},
		{command::TOGGLE_MIXER, [this] { toggle_mixer(); }},
		{command::TOGGLE_PLUGIN_CHAIN, [this] { toggle_plugin_chain(); }},
		{command::TOGGLE_DRUM_RACK, [this] { set_drum_rack_visible(!main_view.is_drum_rack_visible()); }},
		{command::TOGGLE_BUSES, [this] { this->context.toggle_buses(); }},
		{command::PLAY_STOP, [this] { this->context.toggle_playback(); }},
		{command::RETURN_TO_START, [this] {
			 if (!main_view.plugin_chain.activate_selection())
				 this->context.return_to_start();
		 }},
		{command::TOGGLE_LOOP, [this] { this->context.toggle_loop(); }},
		{command::TOGGLE_METRONOME, [this] { this->context.toggle_metronome(); }},
		{command::TOGGLE_COUNT_IN, [this] { this->context.toggle_count_in(); }},
		{command::FINER_GRID, [this] { this->context.set_grid(finer_grid(this->context.project.grid)); }},
		{command::COARSER_GRID, [this] { this->context.set_grid(coarser_grid(this->context.project.grid)); }},
		{command::TRIPLET_GRID, [this] { this->context.set_grid(with_toggled(this->context.project.grid, &Grid::triplets)); }},
		{command::TOGGLE_SNAP, [this] { this->context.set_grid(with_toggled(this->context.project.grid, &Grid::snap)); }},
		{command::ADAPTIVE_GRID, [this] { this->context.set_grid(with_toggled(this->context.project.grid, &Grid::adaptive)); }},
		{command::UNDO, [this] { this->context.undo(); }},
		{command::REDO, [this] { this->context.redo(); }},
		{command::NEW_TRACK, [this] { show_new_track_dialog(); }},
		{command::GROUP_INTO_BUS, [this] {
			 this->context.routes.set_output_to_new_bus(this->context.selection.tracks);
			 show_plugin_chain();
		 }},
		{command::SEND_TO_NEW_BUS, [this] {
			 this->context.routes.add_send_to_new_bus(this->context.selection.tracks);
			 show_plugin_chain();
		 }},
		{command::NEW_BUS, [this] {
			 this->context.routes.add_bus();
			 show_plugin_chain();
		 }},
		{command::TRACK_SETTINGS, [this] { show_track_settings(this->context.selection.tracks.front()); }},
		{command::SPLIT, [this] { this->context.clips.split_selected(this->context.engine.transport.position(), this->context.engine.sample_rate.load()); }},
		{command::DELETE_SELECTION, [this] { this->context.delete_selection(); }},
		{command::RECORD, [this] { this->context.toggle_recording(); }},
		{command::ARM_TRACKS, [this] { this->context.tracks.toggle_selected(&Track::armed, "Arm Track"); }},
		{command::MUTE_TRACKS, [this] { this->context.tracks.toggle_selected(&Track::mute, "Mute Track"); }},
		{command::SOLO_TRACKS, [this] { this->context.tracks.toggle_selected(&Track::solo, "Solo Track"); }},
		{command::BYPASS_TRACK_PLUGINS, [this] { this->context.tracks.toggle_selected(&Track::plugins_bypassed, "Bypass Effects"); }},
		{command::EXPAND_TRACKS, [this] { main_view.track_area.toggle_selected_lanes(); }},
		{command::MOVE_TRACKS_UP, [this] { this->context.tracks.move_selected(-1); }},
		{command::MOVE_TRACKS_DOWN, [this] { this->context.tracks.move_selected(1); }},
		{command::AUDIO_SETTINGS, [this] { show_settings(SettingsView::AUDIO_PAGE); }},
		{command::INTERFACE_SETTINGS, [this] { show_settings(SettingsView::INTERFACE_PAGE); }},
		{command::PLUGIN_SETTINGS, [this] { show_settings(SettingsView::PLUGIN_PAGE); }},
		{command::DESELECT, [this] { this->context.selection.deselect_clips(); }},
		{command::KEYBOARD_SHORTCUTS, [this] { show_shortcuts(); }},
		{command::ABOUT, [this] { show_about(); }},
	};

	command_manager.registerAllCommandsForTarget(this);
	command_manager.setFirstCommandTarget(this);
	addKeyListener(command_manager.getKeyMappings());

	setUsingNativeTitleBar(true);
	setContentNonOwned(&content, true);
	setResizable(true, true);
	setResizeLimits(MIN_WIDTH, MIN_HEIGHT, MAX_SIZE, MAX_SIZE);
	centreWithSize(getWidth(), getHeight());

	overlay.on_close = [this] {
		this->context.exporter.cancel();
		command_manager.commandStatusChanged();
	};
	export_dialog.on_closed = [this] { close_overlay(); };
	export_dialog.on_finished = [this](const ExportResult& result) { show_export_result(result); };
	track_dialog.on_finished = [this] { close_overlay(); };
	track_dialog.on_rack_added = [this] { set_drum_rack_visible(true); };
	message_dialog.on_finished = [this] { close_overlay(); };
	plugin_browser.on_finished = [this] { close_overlay(); };
	main_view.plugin_chain.on_browse = [this](TrackId track, size_t position) { show_plugin_browser(track, position); };
	main_view.track_area.on_add_track = [this] { show_new_track_dialog(); };
	main_view.track_area.on_edit_track = [this](TrackId track) {
		if (this->context.project.is_audio_track(track) && is_allowed_now(command::TRACK_SETTINGS) && !this->context.recorder.is_recording())
			show_track_settings(track);
	};
	main_view.drum_rack.on_unreadable_files = [this](const juce::StringArray& files) {
		show_message("Import Failed", "Couldn't use " + files.joinIntoString(", ") + ". A sound needs a mono or stereo audio file.", {{"OK", {}}});
	};
	main_view.on_show_plugins = [this](TrackId track) { show_plugins_of(track); };
	main_menu.recent_files = [this] { return this->context.session.recent.files; };
	main_menu.can_open_recent = [this] { return is_allowed_now(command::OPEN_PROJECT) && is_available(command::OPEN_PROJECT); };
	main_menu.on_open_recent = [this](const juce::File& file) { project_dialogs.open_recent(file); };

	setVisible(true);
	juce::MessageManager::callAsync([window = juce::Component::SafePointer<MainWindow>(this)] {
		if (window != nullptr)
			window->project_dialogs.check_recovery();
	});

	startTimerHz(FRAMES_PER_SECOND);
}

MainWindow::~MainWindow()
{
	stopTimer();
	clearContentComponent();
}

void MainWindow::closeButtonPressed()
{
	request_quit();
}

void MainWindow::request_quit()
{
	if (context.recorder.is_recording()) {
		context.recorder.stop();
		quit_pending = true;
		return;
	}

	close_overlay();
	project_dialogs.close_project_then([] { juce::JUCEApplication::getInstance()->quit(); });
}

void MainWindow::quit_after_recording()
{
	if (!quit_pending || context.recorder.is_recording())
		return;

	quit_pending = false;
	request_quit();
}

void MainWindow::show_title()
{
	const auto title = context.session.name() + (context.session.has_unsaved_changes() ? UNSAVED_MARK : juce::String()) + " - " + juce::JUCEApplication::getInstance()->getApplicationName();

	if (getName() != title)
		setName(title);
}

void MainWindow::timerCallback()
{
	context.update();
	main_view.update();
	show_title();
	quit_after_recording();
	release_focus_outside_text_fields();
	export_dialog.update();

	if (overlay.is_open()) {
		settings_view.update();
		plugin_browser.update();
	}
}

void MainWindow::release_focus_outside_text_fields()
{
	auto* focused = juce::Component::getCurrentlyFocusedComponent();

	if (focused == nullptr || !main_view.isParentOf(focused) || dynamic_cast<juce::TextEditor*>(focused) != nullptr)
		return;

	focused->giveAwayKeyboardFocus();
}

bool MainWindow::is_allowed_now(juce::CommandID id) const
{
	return !overlay.is_open() || id == command::QUIT;
}

bool MainWindow::is_available(juce::CommandID id) const
{
	switch (id) {
		case command::UNDO:
			return context.edits.can_undo();
		case command::REDO:
			return context.edits.can_redo();
		case command::NEW_PROJECT:
		case command::OPEN_PROJECT:
		case command::SAVE_PROJECT:
		case command::SAVE_PROJECT_AS:
		case command::CLEAN_UP_PROJECT:
		case command::TOGGLE_LOOP:
			return !context.recorder.is_recording();
		case command::EXPORT_MIX:
			return !context.recorder.is_recording() && project_end(context.project, context.engine.sample_rate.load()) > 0;
		case command::SPLIT:
			return !context.selection.clips.empty() && !context.recorder.is_recording();
		case command::DELETE_SELECTION:
			return !context.selection.tracks.empty() || !context.selection.clips.empty() || !context.selection.steps.empty() || context.selection.plugin.is_valid();
		case command::TRACK_SETTINGS:
			return !context.selection.tracks.empty() && context.project.is_audio_track(context.selection.tracks.front()) && !context.recorder.is_recording();
		case command::ARM_TRACKS:
			return std::ranges::any_of(context.selection.tracks, [this](TrackId track) { return context.project.is_audio_track(track); });
		case command::GROUP_INTO_BUS:
			return std::ranges::any_of(context.selection.tracks, [this](TrackId track) { return context.project.find_rack_of(track) == nullptr; });
		case command::SEND_TO_NEW_BUS:
		case command::MUTE_TRACKS:
		case command::SOLO_TRACKS:
		case command::BYPASS_TRACK_PLUGINS:
			return !context.selection.tracks.empty();
		case command::EXPAND_TRACKS:
			return !context.selection.tracks.empty() || context.selection.master;
		case command::MOVE_TRACKS_UP:
		case command::MOVE_TRACKS_DOWN:
			return !context.selection.tracks.empty() && !context.recorder.is_recording();
		default:
			return true;
	}
}

void MainWindow::describe_dynamic_command(juce::CommandID id, juce::ApplicationCommandInfo& info) const
{
	if (id == command::UNDO && context.edits.can_undo())
		info.shortName = "Undo " + context.edits.undo_name();

	if (id == command::REDO && context.edits.can_redo())
		info.shortName = "Redo " + context.edits.redo_name();

	if (id == command::DELETE_SELECTION)
		info.shortName = describe_deletion(context.selection, context.project);

	if (id == command::TOGGLE_MIXER)
		info.setTicked(main_view.is_mixer_visible());

	if (id == command::TOGGLE_PLUGIN_CHAIN)
		info.setTicked(main_view.is_plugin_chain_visible());

	if (id == command::TOGGLE_DRUM_RACK)
		info.setTicked(main_view.is_drum_rack_visible());

	if (id == command::TOGGLE_BUSES)
		info.setTicked(context.project.shows_buses);

	if (id == command::TOGGLE_LOOP)
		info.setTicked(context.project.loop.enabled);

	if (id == command::TOGGLE_METRONOME)
		info.setTicked(context.project.metronome);

	if (id == command::TOGGLE_COUNT_IN)
		info.setTicked(context.project.count_in);

	if (id == command::TOGGLE_SNAP)
		info.setTicked(context.project.grid.snap);

	if (id == command::ADAPTIVE_GRID)
		info.setTicked(context.project.grid.adaptive);

	if (id == command::TRIPLET_GRID)
		info.setTicked(context.project.grid.triplets);
}

juce::ApplicationCommandTarget* MainWindow::getNextCommandTarget()
{
	return nullptr;
}

void MainWindow::getAllCommands(juce::Array<juce::CommandID>& commands)
{
	for (const auto& definition : command_definitions())
		commands.add(definition.id);
}

void MainWindow::getCommandInfo(juce::CommandID id, juce::ApplicationCommandInfo& info)
{
	const auto* definition = find_command(id);

	if (definition == nullptr)
		return;

	info.setInfo(definition->name, definition->name, definition->category, juce::ApplicationCommandInfo::dontTriggerVisualFeedback);
	info.setActive(actions.contains(id) && is_allowed_now(id) && is_available(id));

	if (definition->key != 0)
		info.addDefaultKeypress(definition->key, definition->modifiers);

	describe_dynamic_command(id, info);
}

bool MainWindow::perform(const InvocationInfo& info)
{
	const auto action = actions.find(info.commandID);

	if (action == actions.end() || !is_allowed_now(info.commandID) || !is_available(info.commandID))
		return false;

	action->second();
	return true;
}

void MainWindow::import_file()
{
	import_file_chooser = std::make_unique<juce::FileChooser>("Import Audio File", juce::File::getSpecialLocation(juce::File::userHomeDirectory), importable_audio_wildcard());

	constexpr auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;

	import_file_chooser->launchAsync(flags, [this](const juce::FileChooser& chooser) {
		const auto file = chooser.getResult();

		if (file == juce::File())
			return;

		if (!import_audio_file(context, file))
			show_message("Import Failed", "Couldn't read " + file.getFileName() + " as audio.", {{"OK", {}}});
	});
}

void MainWindow::show_export_dialog()
{
	export_dialog.prepare();
	overlay.open("Export Mix", export_dialog, false);
	command_manager.commandStatusChanged();
}

void MainWindow::show_export_result(const ExportResult& result)
{
	if (result.outcome == ExportResult::Outcome::failed) {
		show_message("Export Failed", result.problem, {{"OK", {}}});
		return;
	}

	const auto peak = juce::String(juce::Decibels::gainToDecibels(result.peak), 1) + " dBFS";
	const auto clipping = result.clipped ? "\nThe mix clipped. Lower the master or the loudest tracks and export again." : "";
	const auto file = result.file;
	show_message("Export Finished", "Saved " + file.getFileName() + ", peak " + peak + "." + clipping, {{"Show in Folder", [file] { file.revealToUser(); }}, {"OK", {}}});
}

void MainWindow::toggle_mixer()
{
	main_view.set_mixer_visible(!main_view.is_mixer_visible());
	command_manager.commandStatusChanged();
}

void MainWindow::toggle_plugin_chain()
{
	const auto visible = !main_view.is_plugin_chain_visible();

	if (!visible)
		context.selection.clear_chain();

	main_view.set_plugin_chain_visible(visible);
	command_manager.commandStatusChanged();
}

void MainWindow::show_plugin_chain()
{
	main_view.set_plugin_chain_visible(true);
	command_manager.commandStatusChanged();
}

void MainWindow::set_drum_rack_visible(bool visible)
{
	if (visible)
		context.selection.clear_chain();

	main_view.set_drum_rack_visible(visible);
	command_manager.commandStatusChanged();
}

void MainWindow::show_plugins_of(TrackId track)
{
	const auto& selected = context.selection.tracks;
	const auto already_shown = track == MASTER_TRACK ? context.selection.master : !selected.empty() && selected.front() == track;

	if (main_view.is_plugin_chain_visible() && already_shown) {
		toggle_plugin_chain();
		return;
	}

	if (track == MASTER_TRACK)
		context.selection.select_master();
	else
		context.selection.select_only(track);

	show_plugin_chain();
}

void MainWindow::show_settings(int page)
{
	settings_view.show_page(page);
	overlay.open("Settings", settings_view);
	command_manager.commandStatusChanged();
}

void MainWindow::show_new_track_dialog()
{
	overlay.open("New Track", track_dialog, false);
	track_dialog.prepare_new();
	command_manager.commandStatusChanged();
}

void MainWindow::show_track_settings(TrackId track)
{
	if (context.project.find_track(track) == nullptr)
		return;

	overlay.open("Track Settings", track_dialog, false);
	track_dialog.prepare_edit(track);
	command_manager.commandStatusChanged();
}

void MainWindow::show_plugin_browser(TrackId track, size_t position)
{
	overlay.open("Add Effect", plugin_browser, false);
	plugin_browser.prepare(track, position);
	command_manager.commandStatusChanged();
}

void MainWindow::close_overlay()
{
	overlay.close();
}

void MainWindow::show_about()
{
	show_message("About " + juce::JUCEApplication::getInstance()->getApplicationName(), "Version " + juce::JUCEApplication::getInstance()->getApplicationVersion() + "\n" + ABOUT_TEXT, {{"OK", {}}});
}

void MainWindow::show_shortcuts()
{
	std::vector<ShortcutGroup> groups;

	for (const auto& definition : command_definitions()) {
		const auto keys = command_manager.getKeyMappings()->getKeyPressesAssignedToCommand(definition.id);

		if (keys.isEmpty())
			continue;

		auto group = std::ranges::find(groups, definition.category, &ShortcutGroup::title);

		if (group == groups.end())
			group = groups.insert(groups.end(), {definition.category, {}});

		group->rows.emplace_back(describe_shortcut(keys.getFirst()), definition.name.trimCharactersAtEnd("."));
	}

	shortcuts_view.show(std::move(groups));
	overlay.open("Keyboard Shortcuts", shortcuts_view);
}

void MainWindow::show_message(const juce::String& title, const juce::String& message, std::vector<MessageChoice> choices)
{
	message_dialog.prepare(message, std::move(choices));
	overlay.open(title, message_dialog, false);
	command_manager.commandStatusChanged();
}
