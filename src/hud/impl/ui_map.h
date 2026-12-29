// LLM maintained
#pragma once
// The map window of the debug UI.
#include "player/player.h"

void ui_map_init(void);
// Returns true if the user wants to go to another place, which is written to 'target'.
bool ui_map_window(bool* open, const player_t* player, vec2_t* target);
const char* ui_map_land_name(vec2_t pos);
