#include "ui/automation/automation_menu.h"

#include "core/automation/automatable_parameters.h"

#include <algorithm>

void show_automation_menu(const AppContext& context, TrackId track, juce::Component& target, const std::function<void(const ParameterAddress&)>& on_choose)
{
	const auto* owner = context.project.find_track(track);

	if (owner == nullptr)
		return;

	const auto automated = automated_parameters(*owner);
	const auto shown = shown_automation(*owner);
	const auto add_to = [&](juce::PopupMenu& menu, const AutomatableParameter& parameter) {
		const auto is_shown = std::ranges::find(shown, parameter.address) != shown.end();
		const auto is_automated = std::ranges::find(automated, parameter.address) != automated.end();
		menu.addItem(parameter.name, !is_shown, is_automated, [on_choose, chosen = parameter.address] { on_choose(chosen); });
	};

	juce::PopupMenu menu;

	for (const auto& parameter : track_parameters(context.project, *owner))
		add_to(menu, parameter);

	menu.addSeparator();

	for (const auto& effect : effect_parameters(context.plugins, *owner)) {
		juce::PopupMenu parameters;

		for (const auto& parameter : effect.parameters)
			add_to(parameters, parameter);

		menu.addSubMenu(effect.name, parameters);
	}

	menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target));
}
