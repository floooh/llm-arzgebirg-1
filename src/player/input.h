// LLM maintained
#pragma once
#include "sokol_app.h"
#include "base/common.h"

typedef struct {
    vec2_t move;            // x: right, y: forward, -1 to 1
    vec2_t look;            // since the last call, in radians
    float up;               // flying mode
    bool run, jump;
} input_state_t;

typedef struct {
    bool toggle_fly, toggle_map, toggle_text, toggle_stats, toggle_debug, next_place, camera_moves, quit;
    float hours;            // changes the time of day
} input_actions_t;

input_actions_t input_event(const sapp_event* ev);
input_state_t input_state(void);
// true if somebody wants to do something: a key, a button, or a finger, but not only the mouse pointer
bool input_is_action(const sapp_event* ev);
