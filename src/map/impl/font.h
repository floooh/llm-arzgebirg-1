// LLM maintained
#pragma once
// A font made of lines, for the map. It has umlauts, can be drawn in any size and direction, and needs no texture.
#include "base/common.h"

// Coordinates are in units of the height of a capital letter: x to the right, y down, 0 is the base line.
// between two letters, the height of a capital letter is 1
#define FONT_SPACING (3.0f / 14.0f)

typedef struct { vec2_t a, b; } font_line_t;

typedef struct {
    const font_line_t* lines;
    int num;
    float advance;              // distance to the next letter
} font_glyph_t;

// symbols of the map, they can be used like characters
typedef enum {
    FONT_NO_SYMBOL,
    FONT_CHURCH,
    FONT_MONASTERY,
    FONT_CASTLE,
    FONT_MOUNTAIN,
    FONT_MINE,
    FONT_HAMMER,
    FONT_FARM,
    FONT_RUIN,
    FONT_ROCK,
    FONT_KILN,
    FONT_TREE,
    FONT_MONUMENT,
    FONT_GALLOWS,
    FONT_WALLS,                 // ruin of a church
    FONT_BRIDGE,
    FONT_GHOST,                 // place of a legend
} font_symbol_t;

void font_init(void);
// Decodes the next UTF-8 character and moves the pointer behind it, 0 at the end.
int font_next_char(const char** text);
// characters which don't exist are spaces
font_glyph_t font_glyph(int c);
float font_width(const char* text);
