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

// The left part of a touch screen moves, the right part looks around. This is where the fingers are, in pixels.
typedef enum { INPUT_STICK_MOVE, INPUT_STICK_LOOK, INPUT_NUM_STICKS } input_stick_id_t;
#define INPUT_STICK_RADIUS (60.0f)  // without the scale of the display
typedef struct {
    bool active;
    vec2_t center, pos;
} input_stick_t;

typedef struct {
    bool toggle_fly, toggle_map, toggle_text, toggle_stats, toggle_debug, next_place, camera_moves, quit;
    float hours;            // changes the time of day
} input_actions_t;

input_actions_t input_event(const sapp_event* ev);
input_state_t input_state(void);
input_stick_t input_stick(input_stick_id_t id);
// true if somebody wants to do something: a key, a button, or a finger, but not only the mouse pointer
bool input_is_action(const sapp_event* ev);
