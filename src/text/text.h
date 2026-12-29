// LLM maintained
#pragma once
// All text for the player depends on the language. Only the debug UI and the loading screen are always in English. Also
// has the names of places, and text which describes a position or a view.
#include <stddef.h>
#include "world/settlement.h"

// this is also the order of translated texts in tables
typedef enum { LANG_EN, LANG_DE, NUM_LANGS } lang_t;

lang_t text_lang(void);
void text_set_lang(lang_t lang);
// chooses one of the two texts
const char* text_tr(const char* en, const char* de);

//=== places ===================================================================
// the debug text font only has ASCII characters, the result is valid until the next call
const char* text_ascii_name(const char* name);
// -1: not found, the name must be ASCII
int text_find_place(const char* name);
// the place around this position, or 0
const place_t* text_nearest_place(vec2_t pos);
// how far away a place is still worth mentioning, 0: never
float text_place_range(place_type_t type);
// "1.2 km", or "1,2 km" in German
void text_distance(float meters, char* text, size_t size);
// "Raschau" or "1.2 km north of Raschau", in UTF-8
void text_locate(vec2_t pos, char* text, size_t size);

// Describes a view in two short lines, for instance "Above Raschau" and "Looking east towards Scheibenberg".
typedef struct {
    char where[48], looking[72];
} text_view_t;
// `landmark` is what the camera looks at (UTF-8), or 0
text_view_t text_describe(vec3_t eye, float yaw, const char* landmark);
