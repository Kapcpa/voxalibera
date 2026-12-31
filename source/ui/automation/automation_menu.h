#pragma once

#include "core/app_context.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

void show_automation_menu(const AppContext& context, TrackId track, juce::Component& target, const std::function<void(const ParameterAddress&)>& on_choose);
