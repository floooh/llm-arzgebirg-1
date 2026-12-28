// LLM maintained
#pragma once
// Names of places in the HUD.
#include <stddef.h>
#include "world/settlement.h"

// the debug text font only has ASCII characters, the result is valid until the next call
const char* places_ascii_name(const char* name);
// -1: not found, the name must be ASCII
int places_find(const char* name);
// the place around this position, or 0
const place_t* places_nearest(vec2_t pos);

// "Raschau" or "1.2 km north of Raschau", in UTF-8
void places_locate(vec2_t pos, char* text, size_t size);

typedef struct {
    vec2_t pos;             // of the player
    float yaw, pitch;
    float fov;              // vertical, in radians
    float width, height;    // of the text canvas in pixels
    float top;              // first row, in characters
    float right;            // free space at the right side, in characters
} places_view_t;

// Towns, villages and mountains at the top of the screen, in the direction where they are.
void places_draw(const places_view_t* view);
// Describes a view in two short lines, for instance "Above Raschau" and "Looking east towards Scheibenberg".
typedef struct {
    char where[48], looking[72];
} places_text_t;
// `landmark` is what the camera looks at (UTF-8), or 0
places_text_t places_describe(vec3_t eye, float yaw, const char* landmark);
// height of this area in characters
#define PLACES_HEIGHT (7.25f)
