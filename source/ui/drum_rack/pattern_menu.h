#pragma once

#include "core/app_context.h"

void show_pattern_clip_menu(AppContext& context, ClipId clip);
void show_new_pattern_clip_menu(AppContext& context, TrackId rack, std::int64_t tick);
