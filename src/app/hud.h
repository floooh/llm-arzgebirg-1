// LLM maintained
#pragma once
// The text on the screen, and the place for the map next to it.
#include "app/attract.h"
#include "app/player.h"
#include "app/settings.h"

#define HUD_TEXT_SCALE (2.0f)       // a whole number, otherwise the letters are uneven

typedef struct {
    const player_t* player;
    const settings_t* settings;
    const attract_view_t* view;     // of the player, or of the camera moves
    int missing;                    // things which weren't created yet, for the numbers
    bool is_touch;                  // this is a touch screen
} hud_t;

// in pixels
typedef struct { vec2_t lo, hi; } hud_area_t;

// in the display pass
void hud_draw(const hud_t* hud);
// The text in the upper left corner is a button for fingers. The position is in pixels.
bool hud_is_button(float x, float y);
// Right of the text and below the names. On a small screen, it covers one of them.
hud_area_t hud_map_area(void);
