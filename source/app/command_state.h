#pragma once

#include "core/app_context.h"
#include "ui/main_view.h"

#include <juce_gui_basics/juce_gui_basics.h>

bool is_available(juce::CommandID id, const AppContext& context);
void describe_state(juce::CommandID id, const AppContext& context, const MainView& view, juce::ApplicationCommandInfo& info);
