// LLM maintained
#include <assert.h>
#include "map/internal/font.h"

#define UNITS (14.0f)               // height of a capital letter in the table below
#define MAX_LINES (2048)
#define MAX_CHARS (128)
#define ARC_STEP (24.0f)            // in degrees

// Each glyph is a list of commands with y up, small letters are 10 high:
//  M x y: move, L x y: line, A cx cy rx ry from to: arc in degrees, a: the same, connected to the last point
typedef struct {
    int c;
    float width;
    const char* path;
} shape_t;

static const shape_t shapes[] = {
    { ' ', 3.0f, "" },
    { 'A', 11.0f, "M 0 0 L 5.5 14 L 11 0 M 1.9 4.8 L 9.1 4.8" },
    { 'B', 9.2f, "M 5 7.4 L 0 7.4 M 0 0 L 0 14 L 5 14 a 5 10.7 3.5 3.3 90 -90 a 5 3.7 4.2 3.7 90 -90 L 0 0" },
    { 'C', 10.8f, "A 6.5 7 6.5 7 48 312" },
    { 'D', 10.5f, "M 0 0 L 0 14 L 4 14 a 4 7 6.5 7 90 -90 L 0 0" },
    { 'E', 8.0f, "M 8 14 L 0 14 L 0 0 L 8 0 M 0 7.3 L 6.8 7.3" },
    { 'F', 7.6f, "M 8 14 L 0 14 L 0 0 M 0 7.3 L 6.5 7.3" },
    { 'G', 12.0f, "A 6.5 7 6.5 7 48 328 L 12 6.6 L 7.5 6.6" },
    { 'H', 9.5f, "M 0 0 L 0 14 M 9.5 0 L 9.5 14 M 0 7.3 L 9.5 7.3" },
    { 'I', 0.0f, "M 0 0 L 0 14" },
    { 'J', 5.5f, "M 5.5 14 L 5.5 4 a 2.7 4 2.8 4 0 -150" },
    { 'K', 9.0f, "M 0 0 L 0 14 M 8.5 14 L 0 5.5 M 3.2 8.6 L 9 0" },
    { 'L', 7.2f, "M 0 14 L 0 0 L 7.5 0" },
    { 'M', 12.0f, "M 0 0 L 0 14 L 6 4 L 12 14 L 12 0" },
    { 'N', 9.5f, "M 0 0 L 0 14 L 9.5 0 L 9.5 14" },
    { 'O', 13.2f, "A 6.6 7 6.6 7 90 450" },
    { 'P', 9.0f, "M 0 0 L 0 14 L 5 14 a 5 10.3 4 3.7 90 -90 L 0 6.6" },
    { 'Q', 13.2f, "A 6.6 7 6.6 7 90 450 M 8.5 3.5 L 12.5 -1" },
    { 'R', 9.3f, "M 0 0 L 0 14 L 5 14 a 5 10.3 4 3.7 90 -90 L 0 6.6 M 5 6.6 L 9.3 0" },
    { 'S', 9.0f, "A 4.6 10.5 4.2 3.5 35 270 a 4.6 3.5 4.6 3.5 90 -145" },
    { 'T', 10.0f, "M 0 14 L 10 14 M 5 14 L 5 0" },
    { 'U', 9.4f, "M 0 14 L 0 5 a 4.7 5 4.7 5 180 360 L 9.4 14" },
    { 'V', 11.0f, "M 0 14 L 5.5 0 L 11 14" },
    { 'W', 16.0f, "M 0 14 L 4 0 L 8 12.5 L 12 0 L 16 14" },
    { 'X', 9.6f, "M 0 14 L 9.6 0 M 0 0 L 9.6 14" },
    { 'Y', 10.0f, "M 0 14 L 5 6.8 L 10 14 M 5 6.8 L 5 0" },
    { 'Z', 9.0f, "M 0 14 L 9 14 L 0 0 L 9 0" },
    { 'a', 8.6f, "A 4.3 5 4.3 5 0 360 M 8.6 10 L 8.6 0" },
    { 'b', 8.6f, "M 0 14 L 0 0 A 4.3 5 4.3 5 0 360" },
    { 'c', 7.4f, "A 4.4 5 4.4 5 48 312" },
    { 'd', 8.6f, "A 4.3 5 4.3 5 0 360 M 8.6 14 L 8.6 0" },
    { 'e', 8.7f, "M 0.1 5.3 L 8.7 5.3 a 4.4 5 4.4 5 5 315" },
    { 'f', 4.4f, "A 5 11 2.9 3 75 180 L 2.1 0 M 0 9.7 L 5 9.7" },
    { 'g', 8.6f, "A 4.3 5 4.3 5 0 360 M 8.6 10 L 8.6 -0.6 a 4.4 -0.6 4.2 3.6 0 -150" },
    { 'h', 7.8f, "M 0 14 L 0 0 M 0 6 a 3.9 6 3.9 4 180 0 L 7.8 0" },
    { 'i', 0.0f, "M 0 0 L 0 10 M 0 13.5 L 0 13.7" },
    { 'j', 1.6f, "M 1.6 10 L 1.6 -1.5 a -0.6 -1.5 2.2 2.5 0 -90 M 1.6 13.5 L 1.6 13.7" },
    { 'k', 7.2f, "M 0 0 L 0 14 M 7 10 L 0 3.6 M 2.7 6 L 7.5 0" },
    { 'l', 0.0f, "M 0 0 L 0 14" },
    { 'm', 12.8f, "M 0 0 L 0 10 M 0 6.5 a 3.2 6.5 3.2 3.5 180 0 L 6.4 0 M 6.4 6.5 a 9.6 6.5 3.2 3.5 180 0 L 12.8 0" },
    { 'n', 7.8f, "M 0 0 L 0 10 M 0 6 a 3.9 6 3.9 4 180 0 L 7.8 0" },
    { 'o', 9.0f, "A 4.5 5 4.5 5 0 360" },
    { 'p', 8.6f, "M 0 10 L 0 -4 A 4.3 5 4.3 5 0 360" },
    { 'q', 8.6f, "A 4.3 5 4.3 5 0 360 M 8.6 10 L 8.6 -4" },
    { 'r', 3.8f, "M 0 0 L 0 10 M 0 5.5 a 4 5.8 4 4.2 180 80" },
    { 's', 6.8f, "A 3.5 7.4 3.1 2.6 35 270 a 3.4 2.4 3.4 2.4 90 -145" },
    { 't', 4.6f, "M 2 13 L 2 3 a 4.8 3 2.8 3 180 275 M 0 9.8 L 4.8 9.8" },
    { 'u', 7.8f, "M 0 10 L 0 4 a 3.9 4 3.9 4 180 360 M 7.8 10 L 7.8 0" },
    { 'v', 8.2f, "M 0 10 L 4.1 0 L 8.2 10" },
    { 'w', 12.4f, "M 0 10 L 3.1 0 L 6.2 9 L 9.3 0 L 12.4 10" },
    { 'x', 7.6f, "M 0 10 L 7.6 0 M 0 0 L 7.6 10" },
    { 'y', 8.4f, "M 0 10 L 4.2 0 M 8.4 10 L 2.7 -4" },
    { 'z', 7.2f, "M 0 10 L 7.2 10 L 0 0 L 7.2 0" },
    { 0xDF, 8.2f, "M 0 0 L 0 10.5 a 3.6 10.5 3.6 3.5 180 -60 L 4.2 7.4 a 4 3.7 4.2 3.7 88 -115" },
    { 0xC4, 11.0f, "M 0 0 L 5.5 14 L 11 0 M 1.9 4.8 L 9.1 4.8 M 2.8 17.5 L 2.8 17.7 M 8.2 17.5 L 8.2 17.7" },
    { 0xD6, 13.2f, "A 6.6 7 6.6 7 90 450 M 4 17.5 L 4 17.7 M 9.2 17.5 L 9.2 17.7" },
    { 0xDC, 9.4f, "M 0 14 L 0 5 a 4.7 5 4.7 5 180 360 L 9.4 14 M 2.2 17.5 L 2.2 17.7 M 7.2 17.5 L 7.2 17.7" },
    { 0xE4, 8.6f, "A 4.3 5 4.3 5 0 360 M 8.6 10 L 8.6 0 M 2.2 13.5 L 2.2 13.7 M 6.8 13.5 L 6.8 13.7" },
    { 0xF6, 9.0f, "A 4.5 5 4.5 5 0 360 M 2.2 13.5 L 2.2 13.7 M 6.8 13.5 L 6.8 13.7" },
    { 0xFC, 7.8f, "M 0 10 L 0 4 a 3.9 4 3.9 4 180 360 M 7.8 10 L 7.8 0 M 1.6 13.5 L 1.6 13.7 M 6.2 13.5 L 6.2 13.7" },
    { '0', 9.0f, "A 4.5 7 4.5 7 0 360" },
    { '1', 4.6f, "M 0.5 11 L 4.2 14 L 4.2 0" },
    { '2', 8.6f, "A 4.3 9.9 4.2 4.1 165 -35 L 0 0 L 8.8 0" },
    { '3', 8.6f, "A 4.1 10.6 3.8 3.4 150 -90 a 4.1 3.6 4.5 3.6 90 -150" },
    { '4', 9.4f, "M 7 0 L 7 14 L 0 4 L 9.6 4" },
    { '5', 8.8f, "M 8 14 L 1.4 14 L 0.7 7.4 a 4.2 4.5 4.6 4.5 140 -148" },
    { '6', 8.8f, "A 4.4 4.5 4.4 4.5 0 360 M 0 4.5 a 8.4 4.5 8.4 9.5 180 105" },
    { '7', 8.6f, "M 0 14 L 8.8 14 L 3.2 0" },
    { '8', 8.8f, "A 4.4 10.5 3.7 3.5 0 360 A 4.4 3.5 4.4 3.5 0 360" },
    { '9', 8.8f, "A 4.4 9.5 4.4 4.5 0 360 M 8.8 9.5 a 0.4 9.5 8.4 9.5 0 -75" },
    { '.', 0.6f, "M 0.3 0.1 L 0.3 0.3" },
    { ',', 1.2f, "M 1 0.3 L 0 -2.6" },
    { ':', 0.6f, "M 0.3 0.1 L 0.3 0.3 M 0.3 8 L 0.3 8.2" },
    { '-', 5.0f, "M 0 5.3 L 5 5.3" },
    { '/', 6.0f, "M 0 -2 L 6 15" },
    { '\'', 0.6f, "M 0.3 14 L 0.3 10.5" },
    { '"', 3.4f, "M 0.3 14 L 0.3 10.5 M 3.1 14 L 3.1 10.5" },
    { FONT_CHURCH, 10.0f, "A 5 3.6 3.8 3.8 0 360 M 5 7.4 L 5 16 M 2 13 L 8 13" },
    { FONT_MONASTERY, 14.0f, "A 7 7 7 7 0 360 M 7 2.5 L 7 11.5 M 3.4 7.8 L 10.6 7.8" },
    { FONT_CASTLE, 12.0f, "M 1 0 L 1 12 L 4 12 L 4 9 L 8 9 L 8 12 L 11 12 L 11 0 L 1 0 M 6 0 L 6 3.5" },
    { FONT_MOUNTAIN, 11.0f, "M 0 0 L 5.5 9.5 L 11 0 L 0 0 M 5.5 2.8 L 5.5 4.2" },
    { FONT_MINE, 14.0f, "M 0 0 L 11 11 M 8.2 13.2 L 13.4 8.6 M 14 0 L 3 11 M 5.8 13.2 L 0.6 8.6" },
    { FONT_HAMMER, 14.0f, "A 7 7 5 5 0 360 M 7 0 L 7 14 M 0 7 L 14 7 M 2 2 L 12 12 M 2 12 L 12 2" },
    { FONT_FARM, 11.0f, "M 0 0 L 0 7 L 5.5 11.5 L 11 7 L 11 0 L 0 0" },
    { FONT_RUIN, 10.0f, "M 0 0 L 10 10 M 0 10 L 10 0" },
    { FONT_ROCK, 12.0f, "M 0 0 L 2.5 7.5 L 5 5.5 L 8 11 L 12 0 L 0 0" },
    { FONT_KILN, 12.0f, "M 0 0 L 2.6 6 a 6 6 3.4 3.4 180 0 L 12 0 L 0 0 M 6 11.5 a 7.2 13 1.6 1.4 230 60" },
    { FONT_TREE, 11.0f, "A 5.5 9 5 5 0 360 M 5.5 7 L 5.5 0 M 2.5 0 L 8.5 0" },
    { FONT_MONUMENT, 9.0f, "M 0 0 L 9 0 M 1.5 0 L 1.5 4 L 7.5 4 L 7.5 0 M 3 4 L 3 11 L 6 11 L 6 4 M 4.5 11 L 4.5 14" },
    { FONT_GALLOWS, 11.0f, "M 0 0 L 6 0 M 2 0 L 2 13 L 10 13 L 10 9 M 2 9 L 5.5 13" },
    { FONT_WALLS, 13.0f, "M 0 0 L 0 11 L 2 11 L 3.5 6 L 6 7.5 L 7.5 4 L 10 5.5 L 11 9 L 13 9 L 13 0 L 0 0" },
    { FONT_BRIDGE, 16.0f, "M 0 0 L 0 6 L 8 8 L 16 6 L 16 0 L 14.5 0 a 11.5 0 3 4 0 180"
        "L 7.5 0 a 4.5 0 3 4 0 180 L 0 0" },
    { FONT_GHOST, 11.0f, "M 0 0 L 0 8 a 5.5 8 5.5 6 180 0 L 11 0 L 8.2 2.6 L 5.5 0 L 2.8 2.6 L 0 0"
        "M 3.6 8 L 3.6 9 M 7.4 8 L 7.4 9" },
};

static struct {
    font_line_t lines[MAX_LINES];
    int num_lines;
    struct { int c, first, num; float width; } glyphs[MAX_CHARS];
} state;

// NOTE: strtof() would make the web version several KB larger
static float next_number(const char** text) {
    const char* s = *text;
    for (; *s == ' '; s++) { }
    const bool negative = *s == '-';
    s += negative ? 1 : 0;
    float value = 0.0f, scale = 0.0f;
    for (; (*s >= '0' && *s <= '9') || *s == '.'; s++) {
        if (*s == '.') {
            scale = 1.0f;
        } else {
            value = value * 10.0f + (float)(*s - '0');
            scale *= 10.0f;
        }
    }
    *text = s;
    value /= fmaxf(scale, 1.0f);
    return negative ? -value : value;
}

static vec2_t add_line(vec2_t a, vec2_t b) {
    assert(state.num_lines < MAX_LINES);
    state.lines[state.num_lines++] = (font_line_t){
        .a = { a.x / UNITS, -a.y / UNITS }, .b = { b.x / UNITS, -b.y / UNITS },
    };
    return b;
}

static void add_shape(const char* s) {
    vec2_t pos = vec2(0, 0);
    while (*s) {
        const char cmd = *s++;
        if (cmd == 'M' || cmd == 'L') {
            const float x = next_number(&s), y = next_number(&s);
            pos = cmd == 'M' ? vec2(x, y) : add_line(pos, vec2(x, y));
        } else if (cmd == 'A' || cmd == 'a') {
            const float cx = next_number(&s), cy = next_number(&s), rx = next_number(&s), ry = next_number(&s);
            const float from = next_number(&s), to = next_number(&s);
            const int num = (int)ceilf(fabsf(to - from) / ARC_STEP) + 1;
            for (int i = 0; i < num; i++) {
                const float a = vm_radians(mix(from, to, step01(i, num)));
                const vec2_t p = vec2(cx + rx * cosf(a), cy + ry * sinf(a));
                pos = i == 0 && cmd == 'A' ? p : add_line(pos, p);
            }
        }
    }
}

void font_init(void) {
    assert(COUNTOF(shapes) <= MAX_CHARS);
    for (int i = 0; i < COUNTOF(shapes); i++) {
        state.glyphs[i].c = shapes[i].c;
        state.glyphs[i].width = shapes[i].width;
        state.glyphs[i].first = state.num_lines;
        add_shape(shapes[i].path);
        state.glyphs[i].num = state.num_lines - state.glyphs[i].first;
    }
}

int font_next_char(const char** text) {
    const uint8_t* s = (const uint8_t*)*text;
    if (*s == 0) {
        return 0;
    }
    // the names only have characters with one or two bytes
    const bool two = (s[0] & 0xE0) == 0xC0 && s[1] != 0;
    *text += two ? 2 : 1;
    return two ? ((s[0] & 0x1F) << 6) | (s[1] & 0x3F) : s[0];
}

font_glyph_t font_glyph(int c) {
    int index = 0;
    for (int i = 0; i < COUNTOF(shapes); i++) {
        if (state.glyphs[i].c == c) {
            index = i;
            break;
        }
    }
    return (font_glyph_t){
        .lines = &state.lines[state.glyphs[index].first],
        .num = state.glyphs[index].num,
        .advance = state.glyphs[index].width / UNITS + FONT_SPACING,
    };
}

float font_width(const char* text) {
    float width = 0.0f;
    for (int c; (c = font_next_char(&text)) != 0;) {
        width += font_glyph(c).advance;
    }
    return fmaxf(width - FONT_SPACING, 0.0f);
}
