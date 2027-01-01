// LLM maintained
#pragma once
// The text on the screen, and the place for the map next to it.
#include "player/camera.h"
#include "player/player.h"
#include "app/settings.h"

#define HUD_TEXT_SCALE (2.0f)       // a whole number, otherwise the letters are uneven

typedef struct {
    const player_t* player;
    const settings_t* settings;
    const camera_t* camera;
    int missing;                    // things which weren't created yet, for the numbers
    bool is_touch;                  // this is a touch screen
} hud_t;

// in pixels
typedef struct {
    vec2_t lo, hi;                  // of the map
    vec2_t panel;                   // upper left corner of the panel with the buttons
    float panel_width;
} hud_layout_t;

void hud_init(void);
// in the display pass
void hud_draw(const hud_t* hud);
// The text in the upper left corner opens the map with a finger. The position is in pixels.
bool hud_is_button(float x, float y);
// The panel is left of the map, or above it on a narrow screen.
hud_layout_t hud_map_layout(bool is_touch);
