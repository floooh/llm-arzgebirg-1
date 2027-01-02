// LLM maintained
#pragma once
// A hiking map which slides into the picture: contour lines, roads, rivers, names. It can be moved and zoomed with the
// mouse or with fingers, and a double click selects a position. A panel next to it has buttons for
// everything which also has a key.
#include "sokol_app.h"
#include "base/common.h"

typedef struct {
    vec2_t lo, hi;              // area for the map in pixels
    vec2_t panel;               // upper left corner of the panel with the buttons
    float panel_width;
    float scale;                // of the letters
    vec2_t pos;                 // of the player
    float altitude;             // of the player in meters
    float yaw, half_fov;        // horizontal
    float hour;                 // time of day
    bool is_flying, has_text, has_sound;    // these buttons are switched on
    float volume;               // of the slider, 0 to 1
    bool is_touch;              // larger buttons, and no keys
} map_view_t;

typedef enum {
    MAP_NO_BUTTON,
    MAP_BUTTON_EARLIER,
    MAP_BUTTON_LATER,
    MAP_BUTTON_NEXT_PLACE,
    MAP_BUTTON_CAMERA_MOVES,
    MAP_BUTTON_FLY,
    MAP_BUTTON_TEXT,
    MAP_BUTTON_SOUND,
    MAP_BUTTON_CLOSE,
    MAP_NUM_BUTTONS,
} map_button_t;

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
// Once for each click on a button. The ones for the time repeat while they are pressed.
map_button_t map_pressed_button(void);
// true if the slider was moved, 0 to 1
bool map_volume(float* volume);
// without the scale of the letters
float map_panel_height(bool is_touch);
// true once after a double click
bool map_target(vec2_t* pos);
