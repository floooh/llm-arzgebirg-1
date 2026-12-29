// LLM maintained
#pragma once
// Names of places in the HUD.
#include "base/common.h"

typedef struct {
    vec2_t pos;             // of the player
    float yaw, pitch;
    float fov;              // vertical, in radians
    float width, height;    // of the text canvas in pixels
    float top;              // first row, in characters
    float right;            // free space at the right side, in characters
} labels_view_t;

// Towns, villages and mountains at the top of the screen, in the direction where they are.
void labels_draw(const labels_view_t* view);
// height of this area in characters
#define LABELS_HEIGHT (7.25f)
