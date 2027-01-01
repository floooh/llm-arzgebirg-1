// LLM maintained
#pragma once
// The towns, the castle of Schwarzenberg and the monastery in Grünhain.
#include "world/impl/settlement_internal.h"

void towns_init_streets(const place_plan_t* place);
void towns_init_monastery_streets(void);
void towns_init(const place_plan_t* place);
void towns_init_monastery(void);

typedef enum {
    TOWN_OUTSIDE,
    TOWN_YARD,          // in front of the houses and close behind them, people and animals walk here all day
    TOWN_GREEN,         // for the geese and goats, nobody plows here
    TOWN_HOPS,          // the ground between them is hoed
    TOWN_GARDEN,        // behind the yards, and everything else inside of a town wall
} town_area_t;
// 'spread' makes the borders irregular, in meters
// inside the wall of the monastery, TOWN_OUTSIDE everywhere else
town_area_t towns_monastery_area(vec2_t p, float spread);
town_area_t towns_area(const place_plan_t* place, vec2_t p, float spread);
bool towns_is_inside(const town_t* town, vec2_t p);
