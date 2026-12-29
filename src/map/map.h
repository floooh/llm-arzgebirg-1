// LLM maintained
#pragma once
// A hiking map which slides into the picture: contour lines, roads, rivers, names. It can be moved and zoomed with the
// mouse or with fingers, and a double click selects a position.
#include "sokol_app.h"
#include "base/common.h"

typedef struct {
    vec2_t lo, hi;              // area for the map in pixels
    float scale;                // of the letters
    vec2_t pos;                 // of the player
    float yaw, half_fov;        // horizontal
} map_view_t;

void map_init(void);
void map_open(bool open);
bool map_is_open(void);
void map_set_zoom(float pixels_per_meter);
// The player has moved to another place, the map must show it.
void map_follow(void);
// returns true if the event was for the map
bool map_event(const sapp_event* ev);
// must be called before the passes
void map_update(const map_view_t* view, float dt);
void map_draw(void);
// true once after a double click
bool map_target(vec2_t* pos);
