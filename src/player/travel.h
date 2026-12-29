// LLM maintained
#pragma once
// Where the player starts, and jumps to other places.
#include "app/args.h"
#include "player/player.h"

void travel_start(player_t* p, const args_t* args);
// 'index' is for settlement_place()
void travel_to_place(player_t* p, int index);
// one after the other, but not into the forest
void travel_to_next_place(player_t* p);
// a flying player keeps the height above the ground
void travel_to(player_t* p, vec2_t pos);
