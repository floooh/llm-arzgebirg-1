// LLM maintained
#pragma once
// The names of places, and text which describes a position or a view.
#include <stddef.h>
#include "world/settlement.h"

// the debug text font only has ASCII characters, the result is valid until the next call
const char* places_ascii_name(const char* name);
// -1: not found, the name must be ASCII
int places_find(const char* name);
// the place around this position, or 0
const place_t* places_nearest(vec2_t pos);
// how far away a place is still worth mentioning, 0: never
float places_max_dist(place_type_t type);
// "1.2 km", or "1,2 km" in German
void places_distance_text(float meters, char* text, size_t size);
// "Raschau" or "1.2 km north of Raschau", in UTF-8
void places_locate(vec2_t pos, char* text, size_t size);

// Describes a view in two short lines, for instance "Above Raschau" and "Looking east towards Scheibenberg".
typedef struct {
    char where[48], looking[72];
} places_text_t;
// `landmark` is what the camera looks at (UTF-8), or 0
places_text_t places_describe(vec3_t eye, float yaw, const char* landmark);
