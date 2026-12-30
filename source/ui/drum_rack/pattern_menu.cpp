#include "ui/drum_rack/pattern_menu.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace
{
	void show(juce::PopupMenu& menu)
	{
		menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
	}
}

void show_pattern_clip_menu(AppContext& context, ClipId id)
{
	const auto* clip = context.project.find_pattern_clip(id);

	if (clip == nullptr)
		return;

	juce::PopupMenu menu;
	menu.addSectionHeader("Pattern");

	for (const auto& pattern : context.project.find_track_of(clip->pattern)->patterns)
		menu.addItem(pattern.name, true, pattern.id == clip->pattern, [&context, id, chosen = pattern.id] { context.patterns.use_pattern(id, chosen); });

	menu.addSeparator();
	menu.addItem("Make a Copy of This Pattern", [&context, id] { context.patterns.use_copy_of_pattern(id); });
	menu.addItem("New Empty Pattern", [&context, id] { context.patterns.use_new_pattern(id); });
	menu.addSeparator();
	menu.addItem("Delete Clip", [&context] { context.clips.remove_selected(); });
	show(menu);
}

void show_new_pattern_clip_menu(AppContext& context, TrackId rack_id, std::int64_t tick)
{
	const auto* rack = context.project.find_track(rack_id);

	if (rack == nullptr)
		return;

	juce::PopupMenu menu;
	menu.addSectionHeader("Add Clip");

	for (const auto& pattern : rack->patterns)
		menu.addItem(pattern.name, [&context, rack_id, tick, chosen = pattern.id] { context.patterns.add_clip(rack_id, chosen, tick); });

	menu.addSeparator();
	menu.addItem("New Empty Pattern", [&context, rack_id, tick] { context.patterns.add_clip_of_new_pattern(rack_id, tick); });
	show(menu);
}
