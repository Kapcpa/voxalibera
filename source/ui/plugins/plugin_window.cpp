#include "ui/plugins/plugin_window.h"

#include "core/media/impulse_import.h"
#include "ui/plugins/builtin_editor.h"
#include "ui/plugins/parametric_eq_editor.h"
#include "ui/theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace
{
	bool is_resizable(const juce::Component& editor)
	{
		const auto* plugin_editor = dynamic_cast<const juce::AudioProcessorEditor*>(&editor);
		return plugin_editor != nullptr && plugin_editor->isResizable();
	}

	std::unique_ptr<juce::Component> create_editor(AppContext& context, PluginProcessor& processor, const juce::String& name)
	{
		const auto import_into_project = [&context](const juce::File& file) {
			const auto relative = import_impulse_file(context.project, file);
			context.plugins.use_media_folder(context.project.folder);
			return relative;
		};

		if (auto* parametric_eq = dynamic_cast<ParametricEq*>(&processor))
			return std::make_unique<ParametricEqEditor>(*parametric_eq, name);

		if (auto* builtin = dynamic_cast<BuiltinProcessor*>(&processor))
			return std::make_unique<BuiltinEditor>(*builtin, name, import_into_project, impulse_wildcard());

		return processor.create_editor();
	}
}

PluginWindow::PluginWindow(const juce::String& title, std::shared_ptr<PluginProcessor> processor, std::unique_ptr<juce::Component> editor) : DocumentWindow(title, theme::WINDOW_BACKGROUND, closeButton), processor(std::move(processor)), editor(std::move(editor))
{
	setUsingNativeTitleBar(true);
	setContentNonOwned(this->editor.get(), true);
	setResizable(is_resizable(*this->editor), false);
	centreWithSize(getWidth(), getHeight());
	setVisible(true);
}

PluginWindow::~PluginWindow()
{
	clearContentComponent();
}

void PluginWindow::update()
{
	if (auto* effect_editor = dynamic_cast<EffectEditor*>(editor.get()))
		effect_editor->update();
}

void PluginWindow::closeButtonPressed()
{
	setVisible(false);
	closed = true;
}

PluginWindows::PluginWindows(AppContext& context) : context(context)
{
}

void PluginWindows::open(PluginId id)
{
	const auto processor = context.plugins.find_instance(id);
	const auto* plugin = context.project.find_plugin(id);
	const auto* track = context.project.find_track_of(id);

	if (processor == nullptr || plugin == nullptr || track == nullptr)
		return;

	if (const auto found = windows.find(id); found != windows.end() && found->second->processor == processor && !found->second->closed) {
		found->second->toFront(true);
		return;
	}

	auto editor = create_editor(context, *processor, plugin->name);

	if (editor == nullptr)
		return;

	windows[id] = std::make_unique<PluginWindow>(plugin->name + " - " + track->name, processor, std::move(editor));
}

void PluginWindows::update()
{
	std::erase_if(windows, [this](const auto& entry) { return entry.second->closed || context.plugins.find_instance(entry.first) != entry.second->processor; });

	for (const auto& [id, window] : windows)
		window->update();
}
