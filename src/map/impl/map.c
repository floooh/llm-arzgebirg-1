// LLM maintained
#include <stdio.h>
#include <string.h>
#include "sokol_gfx.h"
#include "sokol_time.h"
#include "map/impl/font.h"
#include "map/impl/guide.h"
#include "map/map.h"
#include "map/impl/map_data.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "world/ground.h"
#include "world/streams.h"
#include "world/settlement.h"
#include "procgen/building.h"
#include "world/landcover.h"
#include "world/crags.h"
#include "text/lang.h"
#include "text/places.h"
#include "map.glsl.h"

#define MAX_LINES (16 * 1024)
#define MAX_RECTS (768)
#define MAX_SITES (384)
#define MAX_FITS (12)
#define SLIDE_TIME (0.3f)
#define SHADOW (16.0f)
#define FRAME (6.0f)                // white border, see map.glsl
#define START_ZOOM (0.12f)          // pixels per meter
#define MAX_ZOOM (2.5f)
#define ZOOM_STEP (1.16f)
#define DOUBLE_CLICK_TIME (0.4)
#define DOUBLE_CLICK_DIST (8.0f)
#define CHURCH_ZOOM (0.17f)         // from here on, churches have a symbol
#define LANDMARK_ZOOM (0.17f)
#define ROCK_ZOOM (0.2f)
#define KILN_ZOOM (0.24f)
#define PAPER (0xFBF7EA)
#define INK (0x1E1814)
#define GUIDE_WIDTH (390.0f)        // of the text about a place
#define RED (0xA8281C)              // like the links of the web page
#define BROWN (0x7A5A3C)
#define PANEL_BORDER (12.0f)
#define PANEL_HEADER (42.0f)        // the place, and below it the direction and the height
#define BUTTON_GAP (6.0f)
#define BUTTON_ROWS (5)
#define KNOB_WIDTH (10.0f)          // of the slider
#define HELP_LINE (18.0f)
#define REPEAT_DELAY (0.4f)         // while a button is pressed, in seconds
#define REPEAT_TIME (0.1f)

typedef struct { vec2_t lo, hi; } rect_t;

// a symbol or a name with a text for visitors
typedef struct {
    rect_t rect;
    char title[64];
    const char* text;
} map_site_t;

typedef struct {
    float size;                     // of a capital letter in pixels
    float weight;                   // width of the lines
    float slant;
    uint32_t color;                 // 0xRRGGBB
} style_t;

// what is drawn with the lines of this frame, from back to front
typedef enum {
    PART_LABELS, PART_PLAYER, PART_PANEL, PART_PANEL_TEXT, PART_BOX, PART_TEXT, NUM_PARTS
} part_t;

static struct {
    const map_data_t* data;
    sg_pipeline sheet_pip, line_pip;
    sg_bindings sheet_bind, line_bind;
    sg_buffer frame_lines;
    map_line_t lines[MAX_LINES];
    int num_lines;
    map_range_t parts[NUM_PARTS];
    rect_t rects[MAX_RECTS];        // where other text is
    int num_rects;
    map_site_t sites[MAX_SITES];
    int num_sites;
    map_view_t view;
    bool open, follow;
    float slide;                    // 0: hidden, 1: open
    rect_t area;                    // on the screen, without the white border
    vec2_t center;                  // in the world
    float zoom, zoom_target;        // pixels per meter
    float start_zoom;               // without the scale of the letters
    vec2_t zoom_pos;                // this pixel doesn't move while zooming
    bool dragging, hover;
    vec2_t mouse;
    struct { uint64_t time; vec2_t pos; } click;
    struct { bool on_map, valid; int num; vec2_t pos; float dist; } touch;     // on_map: it has started there
    bool has_target;
    vec2_t target;
    struct {
        rect_t rect;
        rect_t buttons[MAP_NUM_BUTTONS];
        map_button_t down, pressed;     // the finger or the mouse is on it, and not yet handled
        float repeat;                   // seconds until it's pressed again
        rect_t slider;
        bool sliding, slider_moved;
        float volume;
    } panel;
} state = {
    .start_zoom = START_ZOOM,
};

// The names of the large rivers, close to these positions.
static const struct { const char* name; float x, z; } rivers[] = {
    { "Schwarzwasser", -4300.0f, -3400.0f }, { "Schwarzwasser", -2350.0f, 1300.0f },
    { "Schwarzwasser", -3750.0f, 2400.0f },  { "Große Mittweida", -900.0f, -300.0f },
    { "Große Mittweida", 2500.0f, 350.0f },  { "Große Mittweida", 4000.0f, 3300.0f },
    { "Pöhlwasser", -500.0f, 900.0f },       { "Pöhlwasser", -1000.0f, 3300.0f },
};

//=== coordinates ==============================================================
static vec2_t to_screen(vec2_t p) {
    const vec2_t middle = vm_lerp(state.area.lo, state.area.hi, 0.5f);
    return mad2(middle, vm_sub(p, state.center), state.zoom);
}

static vec2_t to_world(vec2_t p) {
    const vec2_t middle = vm_lerp(state.area.lo, state.area.hi, 0.5f);
    return mad2(state.center, vm_sub(p, middle), 1.0f / state.zoom);
}

static bool is_inside(const rect_t* r, vec2_t p) {
    return p.x >= r->lo.x && p.x <= r->hi.x && p.y >= r->lo.y && p.y <= r->hi.y;
}

static bool is_in_world(vec2_t p) {
    return fabsf(p.x) < WORLD_HALF && fabsf(p.y) < WORLD_HALF;
}

//=== lines and text ===========================================================
static uint32_t pack_color(uint32_t rgb) {
    return 0xFF000000u | ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | ((rgb >> 16) & 0xFF);
}

static void add_line(vec2_t a, vec2_t b, float width, uint32_t rgb) {
    if (state.num_lines < MAX_LINES) {
        state.lines[state.num_lines++] = (map_line_t){ .a = a, .b = b, .width = width, .color = pack_color(rgb) };
    }
}

static void begin_part(part_t part) {
    state.parts[part].first = state.num_lines;
}

static void end_part(part_t part) {
    state.parts[part].num = state.num_lines - state.parts[part].first;
}

// Small letters look blurred when their lines are between two pixels. So the vertical and horizontal lines of a letter
// and its borders move to whole pixels, and everything between them is stretched.
typedef struct {
    float from[MAX_FITS], to[MAX_FITS];
    int num;
} fit_t;

static void add_fit(fit_t* fit, float x) {
    int i = 0;
    for (; i < fit->num && fit->from[i] < x + 0.01f; i++) {
        if (fit->from[i] > x - 0.01f) {
            return;
        }
    }
    if (fit->num < MAX_FITS) {
        memmove(&fit->from[i + 1], &fit->from[i], (size_t)(fit->num - i) * sizeof(float));
        fit->from[i] = x;
        fit->num++;
    }
}

static void snap_fits(fit_t* fit, float size, float weight) {
    // the middle of a line with an odd width is in the middle of a pixel
    const float offset = ((int)fmaxf(roundf(weight), 1.0f) & 1) ? 0.5f : 0.0f;
    for (int i = 0; i < fit->num; i++) {
        fit->to[i] = roundf(fit->from[i] * size - offset) + offset;
    }
}

static float apply_fits(const fit_t* fit, float size, float x) {
    int i = 1;
    for (; i < fit->num - 1 && x > fit->from[i]; i++) { }
    if (fit->num < 2 || x <= fit->from[0]) {
        return fit->to[0] + (x - fit->from[0]) * size;
    }
    return mix(fit->to[i - 1], fit->to[i], (x - fit->from[i - 1]) / (fit->from[i] - fit->from[i - 1]));
}

static void fit_glyph(const font_glyph_t* glyph, float size, float weight, float slant, fit_t* fx, fit_t* fy) {
    vec2_t lo = vec2(1e6f, 1e6f), hi = vec2(-1e6f, -1e6f);
    for (int i = 0; i < glyph->num; i++) {
        const vec2_t a = glyph->lines[i].a, b = glyph->lines[i].b;
        lo = vm_min(lo, vm_min(a, b));
        hi = vm_max(hi, vm_max(a, b));
        const bool is_long = vm_distance(a, b) > 0.15f;
        if (is_long && fabsf(a.x - b.x) < 1e-3f) {
            add_fit(fx, a.x);
        }
        if (is_long && fabsf(a.y - b.y) < 1e-3f) {
            add_fit(fy, a.y);
        }
    }
    add_fit(fx, lo.x);
    add_fit(fx, hi.x);
    add_fit(fy, lo.y);
    add_fit(fy, hi.y);
    snap_fits(fx, size, weight);
    snap_fits(fy, size, weight);
    if (slant != 0.0f) {
        // there are no vertical lines
        for (int i = 0; i < fx->num; i++) {
            fx->to[i] = fx->from[i] * size;
        }
    }
}

// 'pos' is the left end of the base line
static void add_glyph(const font_glyph_t* glyph, vec2_t pos, float angle, const style_t* style) {
    const float size = style->size * state.view.scale, weight = style->weight * state.view.scale;
    const float c = cosf(angle), s = sinf(angle);
    const bool is_fit = angle == 0.0f && glyph->num > 0;
    fit_t fx = { 0 }, fy = { 0 };
    if (is_fit) {
        fit_glyph(glyph, size, weight, style->slant, &fx, &fy);
        pos = vec2(roundf(pos.x), roundf(pos.y));
    }
    for (int i = 0; i < glyph->num; i++) {
        vec2_t p[2] = { glyph->lines[i].a, glyph->lines[i].b };
        for (int k = 0; k < 2; k++) {
            const float x0 = is_fit ? apply_fits(&fx, size, p[k].x) : p[k].x * size;
            const float y = is_fit ? apply_fits(&fy, size, p[k].y) : p[k].y * size;
            const float x = x0 - style->slant * y;
            p[k] = vec2(pos.x + c * x - s * y, pos.y + s * x + c * y);
        }
        add_line(p[0], p[1], weight, style->color);
    }
}

// Each letter starts at a whole pixel, and the gaps between them have the same size. Not in rotated text, there this
// would look uneven.
static float letter_advance(const font_glyph_t* glyph, float angle, const style_t* style) {
    const float size = style->size * state.view.scale;
    if (angle != 0.0f) {
        return glyph->advance * size;
    }
    return roundf((glyph->advance - FONT_SPACING) * size) + roundf(FONT_SPACING * size + 0.4f);
}

static float text_width(const char* text, const style_t* style) {
    float width = 0.0f;
    for (int c; (c = font_next_char(&text)) != 0;) {
        const font_glyph_t glyph = font_glyph(c);
        width += letter_advance(&glyph, 0.0f, style);
    }
    return width;
}

static void add_text(const char* text, vec2_t pos, float angle, const style_t* style) {
    const vec2_t dir = vec2(cosf(angle), sinf(angle));
    if (angle == 0.0f) {
        pos = vec2(roundf(pos.x), roundf(pos.y));
    }
    for (int c; (c = font_next_char(&text)) != 0;) {
        const font_glyph_t glyph = font_glyph(c);
        add_glyph(&glyph, pos, angle, style);
        pos = mad2(pos, dir, letter_advance(&glyph, angle, style));
    }
}

static bool is_free(const rect_t* r) {
    for (int i = 0; i < state.num_rects; i++) {
        const rect_t* o = &state.rects[i];
        if (r->lo.x < o->hi.x && r->hi.x > o->lo.x && r->lo.y < o->hi.y && r->hi.y > o->lo.y) {
            return false;
        }
    }
    return true;
}

static void reserve(const rect_t* r) {
    if (state.num_rects < MAX_RECTS) {
        state.rects[state.num_rects++] = *r;
    }
}

static void add_site(const rect_t* rect, const char* prefix, const char* name, const char* text) {
    if (text && state.num_sites < MAX_SITES) {
        map_site_t* site = &state.sites[state.num_sites++];
        *site = (map_site_t){ .rect = *rect, .text = text };
        snprintf(site->title, sizeof(site->title), "%s%s", prefix, name);
    }
}

//=== names ====================================================================
static const style_t number_style = { .size = 6.5f, .weight = 1.0f, .color = 0x8A552E };

static style_t place_style(place_type_t type) {
    switch (type) {
        case PLACE_TOWN: return (style_t){ .size = 12.5f, .weight = 2.1f, .color = INK };
        case PLACE_VILLAGE: return (style_t){ .size = 9.5f, .weight = 1.5f, .color = INK };
        case PLACE_MOUNTAIN: return (style_t){ .size = 8.5f, .weight = 1.3f, .color = 0x6B3F1D };
        default: return (style_t){ .size = 8.0f, .weight = 1.15f, .slant = 0.22f, .color = 0x33323A };
    }
}

static font_symbol_t place_symbol(place_type_t type) {
    switch (type) {
        case PLACE_MOUNTAIN: return FONT_MOUNTAIN;
        case PLACE_MONASTERY: return FONT_MONASTERY;
        case PLACE_HAMMER: return FONT_HAMMER;
        case PLACE_MINE: return FONT_MINE;
        case PLACE_FARM: return FONT_FARM;
        case PLACE_DESERTED: return FONT_RUIN;
        default: return FONT_NO_SYMBOL;
    }
}

// the middle is at this position
static rect_t add_symbol(font_symbol_t symbol, vec2_t pos, float size, uint32_t color) {
    const font_glyph_t glyph = font_glyph((int)symbol);
    const style_t style = { .size = size, .weight = 1.2f, .color = color };
    const float s = 0.5f * size * state.view.scale;
    add_glyph(&glyph, vec2(pos.x - 0.85f * s, pos.y + 0.8f * s), 0.0f, &style);
    const float r = 1.25f * s;
    const rect_t rect = { { pos.x - r, pos.y - r }, { pos.x + r, pos.y + r } };
    reserve(&rect);
    return rect;
}

// Tries a few positions around a symbol or the middle of a village. The result is empty if there's no space.
static rect_t add_name(const char* text, const char* text2, vec2_t pos, float dist, const style_t* style) {
    static const vec2_t sides[] = { { 0, -1 }, { 0, 1 }, { 1, 0 }, { -1, 0 }, { 0.8f, -1 }, { -0.8f, -1 } };
    const float scale = state.view.scale, size = style->size * scale, small = 0.85f * size;
    const style_t style2 = { style->size * 0.85f, style->weight * 0.9f, style->slant, style->color };
    const float w1 = text_width(text, style), w2 = text2 ? text_width(text2, &style2) : 0.0f;
    const float hw = 0.5f * fmaxf(w1, w2), hh = 0.5f * (size + (text2 ? 1.5f * small : 0.0f));
    for (int i = 0; i < COUNTOF(sides); i++) {
        const vec2_t mid = vec2(
            pos.x + sides[i].x * (hw + dist * scale), pos.y + sides[i].y * (hh + dist * scale)
        );
        // the letters of the font are also a bit above and below the line
        const float x = hw + 3.0f * scale, y = hh + 0.3f * size;
        const rect_t rect = { { mid.x - x, mid.y - y }, { mid.x + x, mid.y + y } };
        if (!is_free(&rect)) {
            continue;
        }
        reserve(&rect);
        add_text(text, vec2(mid.x - 0.5f * w1, mid.y - hh + size), 0.0f, style);
        if (text2) {
            add_text(text2, vec2(mid.x - 0.5f * w2, mid.y + hh), 0.0f, &style2);
        }
        return rect;
    }
    return (rect_t){ 0 };
}

static void add_places(void) {
    static const place_type_t order[] = {
        PLACE_TOWN, PLACE_VILLAGE, PLACE_MOUNTAIN, PLACE_MONASTERY, PLACE_HAMMER, PLACE_MINE, PLACE_FARM,
        PLACE_DESERTED,
    };
    const int num = settlement_num_places();
    // all symbols first, a name must not cover them
    for (int i = 0; i < num; i++) {
        const place_t* p = settlement_place(i);
        const font_symbol_t symbol = place_symbol(p->type);
        const vec2_t pos = to_screen(p->pos);
        if (symbol != FONT_NO_SYMBOL && is_inside(&state.area, pos)) {
            const rect_t rect = add_symbol(symbol, pos, 9.0f, place_style(p->type).color);
            add_site(&rect, "", p->name, guide_place(p->name));
        }
    }
    for (int i = 0; i < COUNTOF(order) * num; i++) {
        const place_t* p = settlement_place(i % num);
        const vec2_t pos = to_screen(p->pos);
        if (p->type != order[i / num] || !is_inside(&state.area, pos)) {
            continue;
        }
        const style_t style = place_style(p->type);
        char height[16];
        const float altitude = heightmap_altitude(ground_height(p->pos.x, p->pos.y));
        snprintf(height, sizeof(height), "%d", (int)roundf(altitude));
        const float dist = place_symbol(p->type) != FONT_NO_SYMBOL ? 10.0f : (p->type == PLACE_TOWN ? 10.0f : 7.0f);
        const rect_t rect = add_name(p->name, p->type == PLACE_MOUNTAIN ? height : 0, pos, dist, &style);
        add_site(&rect, "", p->name, guide_place(p->name));
    }
}

static void add_churches(void) {
    if (state.zoom < CHURCH_ZOOM * state.view.scale) {
        return;
    }
    for (int i = 0; i < settlement_num_buildings(); i++) {
        const placed_building_t* placed = settlement_building(i);
        const building_t* b = &placed->building;
        const vec2_t pos = to_screen(vec2(placed->pos.x, placed->pos.z));
        if ((b->type != BUILDING_CHURCH && b->type != BUILDING_KEEP) || !is_inside(&state.area, pos)) {
            continue;
        }
        const bool castle = b->type == BUILDING_KEEP;
        const rect_t rect = add_symbol(castle ? FONT_CASTLE : FONT_CHURCH, pos, 10.0f, INK);
        const place_t* place = places_nearest(vec2(placed->pos.x, placed->pos.z));
        if (castle) {
            add_site(&rect, tr("Castle of ", "Burg "), "Schwarzenberg", guide_castle());
        } else if (place) {
            add_site(&rect, tr("Church of ", "Kirche "), place->name, guide_church(place->name));
        }
    }
}

static void add_rocks(void) {
    if (state.zoom < ROCK_ZOOM * state.view.scale) {
        return;
    }
    const style_t style = { .size = 7.5f, .weight = 1.1f, .slant = 0.22f, .color = 0x55504A };
    const char* last = 0;
    for (int i = 0; i < crags_num(); i++) {
        const crag_t* crag = crags_get(i);
        vec2_t pos = to_screen(vec2(crag->center.x, crag->center.z));
        // the cliff of the Scheibenberg has several parts with the same name
        if (!crag->name || crag->name == last || !is_inside(&state.area, pos)) {
            continue;
        }
        last = crag->name;
        const float r = 5.0f * state.view.scale;
        const rect_t space = { { pos.x - r, pos.y - r }, { pos.x + r, pos.y + r } };
        if (!is_free(&space)) {
            // beside the linden which grows on it
            pos.x -= 3.0f * r;
        }
        const rect_t symbol = add_symbol(FONT_ROCK, pos, 8.0f, style.color);
        const rect_t name = add_name(crag->name, 0, pos, 9.0f, &style);
        add_site(&symbol, "", crag->name, guide_rock(crag->name));
        add_site(&name, "", crag->name, guide_rock(crag->name));
    }
}

static font_symbol_t landmark_symbol(landmark_type_t type) {
    switch (type) {
        case LANDMARK_TREE: return FONT_TREE;
        case LANDMARK_MONUMENT: return FONT_MONUMENT;
        case LANDMARK_CHAPEL: return FONT_WALLS;
        case LANDMARK_KILN: return FONT_KILN;
        case LANDMARK_SHAFT: return FONT_MINE;
        case LANDMARK_GALLOWS: return FONT_GALLOWS;
        case LANDMARK_BRIDGE: return FONT_BRIDGE;
        default: return FONT_GHOST;
    }
}

static void add_landmarks(void) {
    const style_t style = { .size = 7.5f, .weight = 1.1f, .slant = 0.22f, .color = 0x5A2E4A };
    const int num = state.zoom < LANDMARK_ZOOM * state.view.scale ? 0 : settlement_num_landmarks();
    // all symbols first, a name must not cover them
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < num; i++) {
            const landmark_t* l = settlement_landmark(i);
            const vec2_t pos = to_screen(l->pos);
            if (is_inside(&state.area, pos)) {
                const rect_t rect = pass == 0 ? add_symbol(landmark_symbol(l->type), pos, 9.0f, style.color) :
                                                add_name(l->name, 0, pos, 10.0f, &style);
                add_site(&rect, "", l->name, guide_landmark(l->name));
            }
        }
    }
}

static void add_kilns(void) {
    if (state.zoom < KILN_ZOOM * state.view.scale) {
        return;
    }
    int index = 0;
    for (int i = 0; i < settlement_num_buildings(); i++) {
        const placed_building_t* placed = settlement_building(i);
        if (placed->building.type != BUILDING_KILN) {
            continue;
        }
        index++;
        const vec2_t pos = to_screen(vec2(placed->pos.x, placed->pos.z));
        const float r = 5.0f * state.view.scale;
        const rect_t space = { { pos.x - r, pos.y - r }, { pos.x + r, pos.y + r } };
        // some of them already have a symbol as a landmark
        if (is_inside(&state.area, pos) && is_free(&space)) {
            const rect_t rect = add_symbol(FONT_KILN, pos, 7.5f, 0x3A3632);
            add_site(&rect, "", tr("Charcoal kiln", "Kohlenmeiler"), guide_kiln(index));
        }
    }
}

// a position on a stream, at this distance in pixels from the point
static vec2_t walk_stream(const stream_t* s, int start, float dist, bool upwards) {
    const stream_point_t* p = &streams_points()[s->first];
    const int step = upwards ? 1 : -1;
    int i = start;
    while (i + step >= 0 && i + step < s->num) {
        const float len = vm_distance(p[i].pos, p[i + step].pos) * state.zoom;
        if (len >= dist) {
            return vm_lerp(p[i].pos, p[i + step].pos, dist / fmaxf(len, 1e-3f));
        }
        dist -= len;
        i += step;
    }
    return p[i].pos;
}

// The letters follow the river, but not every bend of it.
static void add_river(const char* name, vec2_t anchor) {
    const float scale = state.view.scale, spacing = 0.18f;
    const style_t style = { .size = 9.0f, .weight = 1.25f, .slant = 0.25f, .color = 0x1F6399 };
    const float size = style.size * scale;
    float best = 1e30f;
    const stream_t* stream = 0;
    int index = 0;
    for (int i = 0; i < streams_num(); i++) {
        const stream_t* s = streams_get(i);
        // only the large ones have a name
        for (int k = 0; k < s->num && s->area > 20.0f; k++) {
            const float d = vm_distancesq(streams_points()[s->first + k].pos, anchor);
            if (d < best) {
                best = d;
                stream = s;
                index = k;
            }
        }
    }
    int num = 0;
    float width = 0.0f;
    for (const char* t = name; font_next_char(&t) != 0; num++) { }
    width = font_width(name) * size + (float)(num - 1) * spacing * size;
    if (!stream) {
        return;
    }
    // must be read from left to right
    const vec2_t up = walk_stream(stream, index, 0.5f * width, true);
    const vec2_t down = walk_stream(stream, index, 0.5f * width, false);
    const bool upwards = up.x > down.x;
    rect_t rects[32];
    font_glyph_t glyphs[32];
    vec2_t positions[32];
    float angles[32], x = -0.5f * width;
    if (num > COUNTOF(rects)) {
        return;
    }
    const char* text = name;
    for (int i = 0; i < num; i++) {
        glyphs[i] = font_glyph(font_next_char(&text));
        const float half = 0.5f * glyphs[i].advance * size, mid = x + half, reach = 2.6f * size;
        vec2_t p[3];
        for (int k = 0; k < 3; k++) {
            const float d = mid + (float)(k - 1) * reach;
            p[k] = to_screen(walk_stream(stream, index, fabsf(d), (d > 0.0f) == upwards));
        }
        const vec2_t dir = vm_normalize(vm_sub(p[2], p[0]));
        const vec2_t c = vm_lerp(vm_lerp(p[0], p[2], 0.5f), p[1], 0.4f);
        // above the water
        const float off = 0.5f * stream->area / 200.0f * 18.0f * state.zoom + 5.0f * scale;
        positions[i] = vec2(c.x - half * dir.x + off * dir.y, c.y - half * dir.y - off * dir.x);
        angles[i] = atan2f(dir.y, dir.x);
        const vec2_t m = vec2(c.x + (off + 0.5f * size) * dir.y, c.y - (off + 0.5f * size) * dir.x);
        const float r = 0.62f * size;
        rects[i] = (rect_t){ { m.x - r, m.y - r }, { m.x + r, m.y + r } };
        // the letters would touch each other in a sharp bend
        const bool sharp = i > 0 && fabsf(wrap_angle(angles[i] - angles[i - 1])) > 0.32f;
        if (sharp || !is_free(&rects[i]) || !is_inside(&state.area, m)) {
            return;
        }
        x += 2.0f * half + spacing * size;
    }
    for (int i = 0; i < num; i++) {
        reserve(&rects[i]);
        add_glyph(&glyphs[i], positions[i], angles[i], &style);
    }
}

static void add_numbers(void) {
    const float scale = state.view.scale, size = number_style.size * scale;
    const int step = state.zoom > 0.45f * scale ? 50 : 100;
    for (int i = 0; i < state.data->num_numbers; i++) {
        const map_number_t* n = &state.data->numbers[i];
        const vec2_t pos = to_screen(n->pos);
        if (n->height % step != 0 || !is_inside(&state.area, pos)) {
            continue;
        }
        char text[16];
        snprintf(text, sizeof(text), "%d", n->height);
        const float half = 0.5f * font_width(text) * size;
        // space between them, there are enough
        const float r = half + 60.0f * scale;
        const rect_t rect = { { pos.x - half, pos.y - half }, { pos.x + half, pos.y + half } };
        if (is_free(&rect)) {
            reserve(&(rect_t){ { pos.x - r, pos.y - r }, { pos.x + r, pos.y + r } });
            const vec2_t dir = vec2(cosf(n->angle), sinf(n->angle));
            const vec2_t start = vec2(
                pos.x - half * dir.x - 0.5f * size * dir.y, pos.y - half * dir.y + 0.5f * size * dir.x
            );
            add_text(text, start, n->angle, &number_style);
        }
    }
}

static void add_scale_bar(void) {
    const float scale = state.view.scale;
    static const int lengths[] = { 5000, 2000, 1000, 500, 200, 100, 50, 20 };
    int len = lengths[COUNTOF(lengths) - 1];
    for (int i = COUNTOF(lengths) - 1; i >= 0; i--) {
        len = (float)lengths[i] * state.zoom < 130.0f * scale ? lengths[i] : len;
    }
    const float w = (float)len * state.zoom, h = 4.0f * scale;
    const vec2_t p = vec2(state.area.lo.x + 14.0f * scale, state.area.hi.y - 12.0f * scale);
    const style_t style = { .size = 8.0f, .weight = 1.2f, .color = INK };
    add_line(p, vec2(p.x + w, p.y), 1.5f * scale, style.color);
    add_line(vec2(p.x, p.y - h), vec2(p.x, p.y + h), 1.5f * scale, style.color);
    add_line(vec2(p.x + w, p.y - h), vec2(p.x + w, p.y + h), 1.5f * scale, style.color);
    char text[16];
    snprintf(text, sizeof(text), len < 1000 ? "%d m" : "%d km", len < 1000 ? len : len / 1000);
    add_text(text, vec2(p.x + w + 9.0f * scale, p.y + 4.0f * scale), 0.0f, &style);
    reserve(&(rect_t){ { p.x - 8.0f * scale, p.y - 14.0f * scale }, { p.x + w + 60.0f * scale, state.area.hi.y } });
}

//=== player and mouse =========================================================
static void add_player(void) {
    const vec2_t pos = to_screen(state.view.pos);
    if (!is_inside(&state.area, pos)) {
        return;
    }
    const float scale = state.view.scale, c = cosf(state.view.yaw), s = sinf(state.view.yaw);
    const vec2_t tip = vec2(pos.x + 10.0f * scale * s, pos.y - 10.0f * scale * c);
    // an arrow, filled with lines
    for (int i = -4; i <= 4; i++) {
        const float x = 1.5f * (float)i * scale, y = (3.0f + 0.95f * fabsf((float)i)) * scale;
        add_line(tip, vec2(pos.x + c * x - s * y, pos.y + s * x + c * y), 1.8f * scale, 0xD8281A);
    }
}

static const char* land_name(vec2_t p) {
    const land_info_t land = landcover_info(p.x, p.y);
    if (land.stream < 0.0f) {
        return tr("water", "Wasser");
    }
    if (land.road < 0.0f) {
        return tr("road", "Weg");
    }
    if (land.forest > 0.45f) {
        return tr("forest", "Wald");
    }
    switch (land.type) {
        case LAND_WILD: return tr("open land", "offenes Land");
        case LAND_MEADOW: return tr("meadow", "Wiese");
        case LAND_PASTURE: return tr("pasture", "Weide");
        case LAND_GARDEN: return tr("garden", "Garten");
        case LAND_YARD: return tr("yard", "Hof");
        case LAND_SPOIL: return tr("bare stones", "nackte Steine");
        case LAND_CLEARED: return tr("clearing with stumps", "Rodung mit Baumstümpfen");
        default: return tr("field", "Feld");
    }
}

// Breaks the text into lines, returns their number. 'pos' is the start of the first base line.
static int add_paragraph(const char* text, vec2_t pos, float width, float spacing, const style_t* style, bool draw) {
    int num = 0;
    while (*text) {
        char line[128];
        int len = 0;
        for (int end = 1; end < (int)sizeof(line) && text[end - 1]; end++) {
            // a line can end before each space, and at the end of the text
            if (text[end] != ' ' && text[end] != 0) {
                continue;
            }
            memcpy(line, text, (size_t)end);
            line[end] = 0;
            if (len > 0 && text_width(line, style) > width) {
                break;
            }
            len = end;
        }
        if (len == 0) {
            break;
        }
        line[len] = 0;
        if (draw) {
            add_text(line, vec2(pos.x, pos.y + spacing * (float)num), 0.0f, style);
        }
        num++;
        text += len;
        text += *text == ' ' ? 1 : 0;
    }
    return num;
}

// what the mouse points at
static const map_site_t* find_site(vec2_t p) {
    for (int i = 0; i < state.num_sites; i++) {
        if (is_inside(&state.sites[i].rect, state.mouse)) {
            return &state.sites[i];
        }
    }
    // between the houses
    const place_t* place = places_nearest(p);
    const land_type_t land = landcover_info(p.x, p.y).type;
    const char* text = place ? guide_place(place->name) : 0;
    if (text && (land == LAND_YARD || land == LAND_GARDEN)) {
        static map_site_t site;
        site.text = text;
        snprintf(site.title, sizeof(site.title), "%s", place->name);
        return &site;
    }
    return 0;
}

// one wide line without round ends is a box
static void add_box(vec2_t lo, vec2_t hi, uint32_t rgb) {
    const float y = 0.5f * (lo.y + hi.y);
    add_line(vec2(lo.x, y), vec2(hi.x, y), hi.y - lo.y, rgb);
}

static void add_tooltip(void) {
    const vec2_t p = to_world(state.mouse);
    if (!state.hover || state.dragging || !is_in_world(p)) {
        return;
    }
    const float scale = state.view.scale, border = 10.0f * scale;
    const map_site_t* site = find_site(p);
    char title[80], info[96];
    if (site) {
        snprintf(title, sizeof(title), "%s", site->title);
    } else {
        places_locate(p, title, sizeof(title));
    }
    const int height = (int)roundf(heightmap_altitude(ground_height(p.x, p.y)));
    const int x = (int)roundf(p.x), z = (int)roundf(p.y);
    snprintf(info, sizeof(info), "%d m, %s, x %d, z %d", height, land_name(p), x, z);
    const style_t title_style = { .size = site ? 12.0f : 10.0f, .weight = site ? 2.0f : 1.3f, .color = INK };
    const style_t text_style = { .size = 10.0f, .weight = 1.2f, .color = INK };
    const style_t info_style = { .size = 9.0f, .weight = 1.1f, .color = BROWN };
    const float title_size = title_style.size * scale, spacing = roundf(1.75f * text_style.size * scale);
    float w = fmaxf(text_width(title, &title_style), text_width(info, &info_style));
    int num = 0;
    if (site) {
        w = fmaxf(w, fminf(GUIDE_WIDTH * scale, sapp_widthf() - 4.0f * border));
        num = add_paragraph(site->text, vec2(0.0f, 0.0f), w, spacing, &text_style, false);
    }
    const float text_height = num > 0 ? spacing * (float)num + 4.0f * scale : 0.0f;
    const float h = title_size + text_height + 1.1f * spacing + 2.0f * border;
    w += 2.0f * border;
    // on the other side of the mouse where there's no space, but never outside of the screen
    const float gap = 14.0f * scale, right = sapp_widthf() - 2.0f * scale, bottom = sapp_heightf() - 2.0f * scale;
    const bool left = state.mouse.x + gap + w > state.area.hi.x, above = state.mouse.y + gap + h > state.area.hi.y;
    const vec2_t lo = vec2(
        fmaxf(fminf(state.mouse.x + (left ? -gap - w : gap), right - w), 2.0f * scale),
        fmaxf(fminf(state.mouse.y + (above ? -gap - h : gap), bottom - h), 2.0f * scale)
    );
    const vec2_t hi = vec2(lo.x + w, lo.y + h);
    begin_part(PART_BOX);
    add_box(vec2(lo.x - scale, lo.y - scale), vec2(hi.x + scale, hi.y + scale), 0x40332A);
    add_box(lo, hi, PAPER);
    end_part(PART_BOX);
    begin_part(PART_TEXT);
    const vec2_t start = vec2(lo.x + border, lo.y + border + title_size);
    add_text(title, start, 0.0f, &title_style);
    if (site) {
        const vec2_t pos = vec2(start.x, start.y + spacing + 2.0f * scale);
        add_paragraph(site->text, pos, w - 2.0f * border, spacing, &text_style, true);
    }
    add_text(info, vec2(start.x, lo.y + h - border), 0.0f, &info_style);
    end_part(PART_TEXT);
}

//=== panel ====================================================================
// A line of text between two positions, smaller if there isn't enough space.
static void add_fitting_text(const char* text, vec2_t pos, float width, float align, style_t style) {
    float w = text_width(text, &style);
    if (w > width) {
        style.size *= width / w;
        w = text_width(text, &style);
    }
    add_text(text, vec2(pos.x + align * (width - w), pos.y), 0.0f, &style);
}

static bool is_button_on(map_button_t button) {
    return (button == MAP_BUTTON_FLY && state.view.is_flying) || (button == MAP_BUTTON_TEXT && state.view.has_text)
        || (button == MAP_BUTTON_SOUND && state.view.has_sound);
}

static bool is_button_dark(map_button_t button) {
    return state.panel.down == button || is_button_on(button);
}

static void add_button_box(map_button_t button, vec2_t lo, vec2_t hi) {
    state.panel.buttons[button] = (rect_t){ lo, hi };
    const float line = roundf(state.view.scale);
    const bool hover = !state.view.is_touch && is_inside(&state.panel.buttons[button], state.mouse);
    add_box(lo, hi, hover ? RED : 0x5B4636);
    const uint32_t color = state.panel.down == button ? RED : is_button_on(button) ? 0x3A3028 : 0xF1E8CF;
    add_box(vec2(lo.x + line, lo.y + line), vec2(hi.x - line, hi.y - line), color);
}

static void add_button_text(map_button_t button, const char* text, const char* key) {
    const float scale = state.view.scale, border = 9.0f * scale;
    const rect_t* r = &state.panel.buttons[button];
    const bool dark = is_button_dark(button), has_key = key && !state.view.is_touch;
    const style_t style = { .size = 9.5f, .weight = 1.3f, .color = dark ? PAPER : INK };
    const style_t key_style = { .size = 8.0f, .weight = 1.1f, .color = dark ? 0xD8C8A8 : BROWN };
    const float y = 0.5f * (r->lo.y + r->hi.y + style.size * scale);
    const float key_width = has_key ? text_width(key, &key_style) + border : 0.0f;
    const float width = r->hi.x - r->lo.x - 2.0f * border - key_width;
    add_fitting_text(text, vec2(r->lo.x + border, y), width, has_key ? 0.0f : 0.5f, style);
    if (has_key) {
        add_text(key, vec2(r->hi.x - border - key_width + border, y), 0.0f, &key_style);
    }
}

// 'dir' is -1 or 1
static void add_button_arrow(map_button_t button, float dir) {
    const float size = 5.0f * state.view.scale;
    const vec2_t p = vm_lerp(state.panel.buttons[button].lo, state.panel.buttons[button].hi, 0.5f);
    const uint32_t color = is_button_dark(button) ? PAPER : INK;
    const vec2_t tip = vec2(p.x + 0.5f * dir * size, p.y);
    add_line(vec2(p.x - 0.5f * dir * size, p.y - size), tip, 1.8f * state.view.scale, color);
    add_line(vec2(p.x - 0.5f * dir * size, p.y + size), tip, 1.8f * state.view.scale, color);
}

// a loudspeaker, with waves or with a cross
static void add_button_speaker(map_button_t button) {
    const float s = state.view.scale, line = 1.5f * s;
    const vec2_t p = vm_lerp(state.panel.buttons[button].lo, state.panel.buttons[button].hi, 0.5f);
    const uint32_t color = is_button_dark(button) ? PAPER : INK;
    static const vec2_t outline[] = {
        { -9.0f, -2.5f }, { -6.0f, -2.5f }, { -1.5f, -6.0f }, { -1.5f, 6.0f }, { -6.0f, 2.5f }, { -9.0f, 2.5f },
    };
    for (int i = 0; i < COUNTOF(outline); i++) {
        add_line(mad2(p, outline[i], s), mad2(p, outline[(i + 1) % COUNTOF(outline)], s), line, color);
    }
    if (!state.view.has_sound) {
        add_line(vec2(p.x + 3.0f * s, p.y - 3.0f * s), vec2(p.x + 9.0f * s, p.y + 3.0f * s), line, color);
        add_line(vec2(p.x + 3.0f * s, p.y + 3.0f * s), vec2(p.x + 9.0f * s, p.y - 3.0f * s), line, color);
        return;
    }
    for (int i = 0; i < 2; i++) {
        const float r = (4.0f + 4.0f * (float)i) * s;
        for (int k = -2; k < 2; k++) {
            const float a = 0.4f * (float)k, b = a + 0.4f;
            add_line(vec2(p.x + s + r * cosf(a), p.y + r * sinf(a)), vec2(p.x + s + r * cosf(b), p.y + r * sinf(b)),
                line, color);
        }
    }
}

// The area for the finger is as high as a button.
static void add_slider(vec2_t lo, vec2_t hi) {
    state.panel.slider = (rect_t){ lo, hi };
    const float s = state.view.scale, half = 0.5f * KNOB_WIDTH * s, y = roundf(0.5f * (lo.y + hi.y));
    const float line = roundf(s), track = roundf(2.0f * s), height = roundf(0.32f * (hi.y - lo.y));
    const float x = roundf(mix(lo.x + half, hi.x - half, state.view.volume));
    const bool hover = state.panel.sliding
        || (!state.view.is_touch && is_inside(&state.panel.slider, state.mouse));
    add_box(vec2(lo.x, y - track), vec2(hi.x, y + track), 0xD8C8A8);
    add_box(vec2(lo.x, y - track), vec2(x, y + track), 0x5B4636);
    add_box(vec2(x - half, y - height), vec2(x + half, y + height), hover ? RED : 0x5B4636);
    add_box(vec2(x - half + line, y - height + line), vec2(x + half - line, y + height - line),
        state.panel.sliding ? RED : 0xF1E8CF);
}

static void move_slider(vec2_t pos) {
    const rect_t* r = &state.panel.slider;
    const float half = 0.5f * KNOB_WIDTH * state.view.scale;
    state.panel.volume = sat((pos.x - r->lo.x - half) / fmaxf(r->hi.x - r->lo.x - 2.0f * half, 1.0f));
    state.panel.slider_moved = true;
}

bool map_volume(float* volume) {
    const bool moved = state.panel.slider_moved;
    state.panel.slider_moved = false;
    *volume = state.panel.volume;
    return moved;
}

static const struct { const char* keys[NUM_LANGS]; const char* text[NUM_LANGS]; } panel_help[] = {
    { { "WASD", "WASD" },   { "walk, with Shift: run", "gehen, mit Shift: rennen" } },
    { { "Space", "Leer" },  { "jump", "springen" } },
    { { "Q, E", "Q, E" },   { "turn left and right", "nach links und rechts drehen" } },
    { { "Map", "Karte" },   { "double click: go there", "Doppelklick: dorthin" } },
};

static float button_height(bool is_touch) {
    return is_touch ? 36.0f : 28.0f;
}

float map_panel_height(bool is_touch) {
    const float help = HELP_LINE * (is_touch ? 1.0f : (float)COUNTOF(panel_help));
    return 2.0f * PANEL_BORDER + PANEL_HEADER + (float)BUTTON_ROWS * (button_height(is_touch) + BUTTON_GAP) + help;
}

static void add_panel_shadow(const rect_t* r) {
    for (int i = 8; i > 0; i--) {
        const float d = 1.5f * (float)i * state.view.scale, y = 0.5f * (r->lo.y + r->hi.y);
        if (state.num_lines < MAX_LINES) {
            state.lines[state.num_lines++] = (map_line_t){
                .a = { r->lo.x - d, y }, .b = { r->hi.x + d, y },
                .width = r->hi.y - r->lo.y + 2.0f * d, .color = 0x10000000u,
            };
        }
    }
}

static void add_header(vec2_t pos, float width) {
    static const char* dirs[NUM_LANGS][8] = {
        { "north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west" },
        { "Norden", "Nordosten", "Osten", "Südosten", "Süden", "Südwesten", "Westen", "Nordwesten" },
    };
    const float scale = state.view.scale;
    const place_t* place = places_nearest(state.view.pos);
    const int dir = (int)floorf(state.view.yaw / (0.25f * VECMATH_PI) + 8.5f) & 7;
    char text[64];
    snprintf(text, sizeof(text), tr("looking %s, %d m", "Blick nach %s, %d m"), dirs[lang_get()][dir],
        (int)state.view.altitude);
    const style_t title = { .size = 14.0f, .weight = 2.2f, .color = INK };
    const style_t info = { .size = 9.0f, .weight = 1.1f, .color = BROWN };
    add_fitting_text(place ? place->name : "Miriquidi", vec2(pos.x, pos.y + 15.0f * scale), width, 0.0f, title);
    add_fitting_text(text, vec2(pos.x, pos.y + 32.0f * scale), width, 0.0f, info);
}

static void add_help(vec2_t pos, float width) {
    const float scale = state.view.scale;
    const style_t key = { .size = 9.5f, .weight = 1.1f, .color = BROWN };
    const style_t style = { .size = 9.5f, .weight = 1.1f, .color = INK };
    if (state.view.is_touch) {
        const char* text = tr("Tap twice on the map to go there", "Zweimal auf die Karte tippen: dorthin");
        add_fitting_text(text, vec2(pos.x, pos.y + 13.0f * scale), width, 0.5f, key);
        return;
    }
    const lang_t lang = lang_get();
    for (int i = 0; i < COUNTOF(panel_help); i++) {
        const float y = pos.y + (HELP_LINE * (float)i + 13.0f) * scale, x = 56.0f * scale;
        add_text(panel_help[i].keys[lang], vec2(pos.x, y), 0.0f, &key);
        add_fitting_text(panel_help[i].text[lang], vec2(pos.x + x, y), width - x, 0.0f, style);
    }
}

// It slides in from the left.
static void add_panel(void) {
    const map_view_t* v = &state.view;
    const float scale = v->scale, border = PANEL_BORDER * scale, gap = BUTTON_GAP * scale;
    const float hidden = (1.0f - smooth(0.0f, 1.0f, state.slide)) * (v->panel.x + v->panel_width + SHADOW * scale);
    const vec2_t lo = vec2(roundf(v->panel.x - hidden), roundf(v->panel.y));
    const vec2_t hi = vec2(lo.x + roundf(v->panel_width), lo.y + roundf(map_panel_height(v->is_touch) * scale));
    state.panel.rect = (rect_t){ lo, hi };
    const float left = lo.x + border, right = hi.x - border, middle = roundf(0.5f * (left + right));
    const float height = button_height(v->is_touch) * scale;
    const float half = roundf(0.5f * gap), arrow = roundf(fmaxf(1.3f * height, 0.25f * (right - left)));
    float rows[BUTTON_ROWS];
    for (int i = 0; i < BUTTON_ROWS; i++) {
        rows[i] = roundf(lo.y + border + PANEL_HEADER * scale + (float)i * (height + gap));
    }
    begin_part(PART_PANEL);
    add_panel_shadow(&state.panel.rect);
    add_box(lo, hi, PAPER);
    add_button_box(MAP_BUTTON_EARLIER, vec2(left, rows[0]), vec2(left + arrow, rows[0] + height));
    add_button_box(MAP_BUTTON_LATER, vec2(right - arrow, rows[0]), vec2(right, rows[0] + height));
    add_button_box(MAP_BUTTON_NEXT_PLACE, vec2(left, rows[1]), vec2(middle - half, rows[1] + height));
    add_button_box(MAP_BUTTON_CAMERA_MOVES, vec2(middle + half, rows[1]), vec2(right, rows[1] + height));
    add_button_box(MAP_BUTTON_FLY, vec2(left, rows[2]), vec2(middle - half, rows[2] + height));
    add_button_box(MAP_BUTTON_TEXT, vec2(middle + half, rows[2]), vec2(right, rows[2] + height));
    add_button_box(MAP_BUTTON_SOUND, vec2(left, rows[3]), vec2(left + arrow, rows[3] + height));
    add_slider(vec2(left + arrow + 2.0f * gap, rows[3]), vec2(right, rows[3] + height));
    add_button_box(MAP_BUTTON_CLOSE, vec2(left, rows[4]), vec2(right, rows[4] + height));
    end_part(PART_PANEL);
    begin_part(PART_PANEL_TEXT);
    add_header(vec2(left, lo.y + border), right - left);
    add_button_arrow(MAP_BUTTON_EARLIER, -1.0f);
    add_button_arrow(MAP_BUTTON_LATER, 1.0f);
    char text[16];
    snprintf(text, sizeof(text), "%d:%02d", (int)v->hour, (int)(v->hour * 60.0f) % 60);
    const style_t clock = { .size = 13.0f, .weight = 1.8f, .color = INK };
    const vec2_t clock_pos = vec2(left + arrow, rows[0] + 0.5f * (height + clock.size * scale));
    add_fitting_text(text, clock_pos, right - left - 2.0f * arrow, 0.5f, clock);
    add_button_text(MAP_BUTTON_NEXT_PLACE, tr("Next place", "Nächster Ort"), "N");
    add_button_text(MAP_BUTTON_CAMERA_MOVES, tr("Scenic flight", "Rundflug"), "C");
    add_button_text(MAP_BUTTON_FLY, tr("Fly", "Fliegen"), "F");
    add_button_text(MAP_BUTTON_TEXT, tr("Show hints", "Hinweise"), "H");
    add_button_speaker(MAP_BUTTON_SOUND);
    add_button_text(MAP_BUTTON_CLOSE, tr("Close the map", "Karte schließen"), "M, Tab");
    add_help(vec2(left, rows[4] + height + gap), right - left);
    end_part(PART_PANEL_TEXT);
}

// returns true if this position is on the panel
static bool press_panel(vec2_t pos) {
    if (!is_inside(&state.panel.rect, pos)) {
        return false;
    }
    for (map_button_t i = MAP_NO_BUTTON + 1; i < MAP_NUM_BUTTONS; i++) {
        if (is_inside(&state.panel.buttons[i], pos)) {
            state.panel.down = state.panel.pressed = i;
            state.panel.repeat = REPEAT_DELAY;
        }
    }
    if (is_inside(&state.panel.slider, pos)) {
        state.panel.sliding = true;
        move_slider(pos);
    }
    return true;
}

static void release_panel(void) {
    state.panel.down = MAP_NO_BUTTON;
    state.panel.sliding = false;
}

static void repeat_button(float dt) {
    const map_button_t down = state.panel.down;
    if (down != MAP_BUTTON_EARLIER && down != MAP_BUTTON_LATER) {
        return;
    }
    state.panel.repeat -= dt;
    if (state.panel.repeat <= 0.0f) {
        state.panel.pressed = down;
        state.panel.repeat = REPEAT_TIME;
    }
}

map_button_t map_pressed_button(void) {
    const map_button_t res = state.panel.pressed;
    state.panel.pressed = MAP_NO_BUTTON;
    return res;
}

//=== moving the map ===========================================================
static float min_zoom(void) {
    const vec2_t size = vm_sub(state.area.hi, state.area.lo);
    return fminf(size.x, size.y) / (WORLD_SIZE * 1.02f);
}

static void limit_center(void) {
    const vec2_t size = vm_sub(state.area.hi, state.area.lo);
    const float x = fmaxf(WORLD_HALF * 1.02f - 0.5f * size.x / state.zoom, 0.0f);
    const float y = fmaxf(WORLD_HALF * 1.02f - 0.5f * size.y / state.zoom, 0.0f);
    state.center = vec2(vm_clamp(state.center.x, -x, x), vm_clamp(state.center.y, -y, y));
}

static void set_zoom(float zoom, vec2_t pixel) {
    state.zoom_target = vm_clamp(zoom, min_zoom(), MAX_ZOOM * state.view.scale);
    state.zoom_pos = pixel;
}

static void move_zoom(float dt) {
    const vec2_t before = to_world(state.zoom_pos);
    const float t = dampf(16.0f, dt);
    state.zoom = state.zoom * powf(state.zoom_target / state.zoom, t);
    const vec2_t after = to_world(state.zoom_pos);
    if (!state.follow) {
        state.center = vm_add(state.center, vm_sub(before, after));
    }
}

static void drag(vec2_t delta) {
    state.center = mad2(state.center, delta, -1.0f / state.zoom);
    state.follow = false;
}

// the second click at the same place selects it
static void click(vec2_t pos) {
    const bool is_double = state.click.time != 0 && stm_sec(stm_since(state.click.time)) < DOUBLE_CLICK_TIME
        && vm_distance(state.click.pos, pos) < DOUBLE_CLICK_DIST * state.view.scale;
    state.click.time = is_double ? 0 : stm_now();
    state.click.pos = pos;
    const vec2_t target = to_world(pos);
    if (is_double && is_in_world(target)) {
        state.target = target;
        state.has_target = true;
        state.follow = false;
    }
}

static bool touch_event(const sapp_event* ev) {
    const vec2_t a = vec2(ev->touches[0].pos_x, ev->touches[0].pos_y);
    const vec2_t b = ev->num_touches > 1 ? vec2(ev->touches[1].pos_x, ev->touches[1].pos_y) : a;
    const vec2_t mid = vm_lerp(a, b, 0.5f);
    const bool inside = is_inside(&state.area, mid);
    if (ev->type == SAPP_EVENTTYPE_TOUCHES_MOVED && state.panel.sliding) {
        move_slider(a);
        return true;
    }
    if (ev->type == SAPP_EVENTTYPE_TOUCHES_BEGAN && ev->num_touches == 1 && press_panel(a)) {
        state.touch.on_map = false;
        return true;
    }
    if (ev->type == SAPP_EVENTTYPE_TOUCHES_BEGAN) {
        state.touch.on_map = inside;
    } else if (ev->type != SAPP_EVENTTYPE_TOUCHES_MOVED) {
        // a finger which walks can end here, and the player must stop then
        state.touch.valid = false;
        release_panel();
        return false;
    }
    if (!inside || !state.touch.on_map) {
        return false;
    }
    const float dist = vm_distance(a, b);
    // a finger more or less must not move the map
    const bool valid = state.touch.valid && state.touch.num == ev->num_touches;
    if (ev->type == SAPP_EVENTTYPE_TOUCHES_BEGAN && ev->num_touches == 1) {
        click(a);
        // a tap shows the same text as the mouse, until the map moves
        state.mouse = a;
        state.hover = !state.has_target;
    } else if (ev->type == SAPP_EVENTTYPE_TOUCHES_MOVED && valid) {
        if (ev->num_touches > 1 || vm_distance(a, state.mouse) > DOUBLE_CLICK_DIST * state.view.scale) {
            state.hover = false;
        }
        drag(vm_sub(mid, state.touch.pos));
        if (ev->num_touches > 1 && state.touch.dist > 1.0f) {
            set_zoom(state.zoom_target * dist / state.touch.dist, mid);
        }
    }
    state.touch.valid = true;
    state.touch.num = ev->num_touches;
    state.touch.pos = mid;
    state.touch.dist = dist;
    return true;
}

bool map_event(const sapp_event* ev) {
    if (!state.open) {
        return false;
    }
    const vec2_t mouse = vec2(ev->mouse_x, ev->mouse_y);
    switch (ev->type) {
        case SAPP_EVENTTYPE_MOUSE_MOVE:
            state.mouse = mouse;
            if (state.panel.sliding) {
                move_slider(mouse);
                return true;
            }
            state.hover = is_inside(&state.area, mouse);
            if (state.dragging) {
                drag(vec2(ev->mouse_dx, ev->mouse_dy));
            }
            return true;
        case SAPP_EVENTTYPE_MOUSE_LEAVE:
            state.hover = state.dragging = false;
            release_panel();
            return true;
        case SAPP_EVENTTYPE_MOUSE_DOWN:
            if (ev->mouse_button == SAPP_MOUSEBUTTON_LEFT && press_panel(mouse)) {
                return true;
            }
            if (!is_inside(&state.area, mouse)) {
                return is_inside(&state.panel.rect, mouse);
            }
            if (ev->mouse_button == SAPP_MOUSEBUTTON_LEFT) {
                state.dragging = true;
                click(mouse);
            }
            return true;
        case SAPP_EVENTTYPE_MOUSE_UP:
            state.dragging = false;
            release_panel();
            return false;
        case SAPP_EVENTTYPE_MOUSE_SCROLL:
            if (is_inside(&state.area, mouse)) {
                set_zoom(state.zoom_target * powf(ZOOM_STEP, vm_clamp(ev->scroll_y, -4.0f, 4.0f)), mouse);
                // otherwise the player stays in the middle
                state.follow = false;
            }
            return true;
        case SAPP_EVENTTYPE_TOUCHES_BEGAN:
        case SAPP_EVENTTYPE_TOUCHES_MOVED:
        case SAPP_EVENTTYPE_TOUCHES_ENDED:
        case SAPP_EVENTTYPE_TOUCHES_CANCELLED:
            return touch_event(ev);
        default:
            return false;
    }
}

void map_open(bool open) {
    state.open = open;
    state.hover = state.dragging = state.touch.valid = false;
    state.click.time = 0;
    release_panel();
    state.panel.pressed = MAP_NO_BUTTON;
    if (open) {
        state.follow = true;
    }
}

void map_set_zoom(float pixels_per_meter) {
    // from the args, so it could be anything
    state.start_zoom = vm_clamp(pixels_per_meter, 0.01f, MAX_ZOOM);
}

bool map_is_open(void) {
    return state.open;
}

void map_follow(void) {
    state.follow = true;
}

bool map_target(vec2_t* pos) {
    const bool res = state.has_target;
    state.has_target = false;
    *pos = state.target;
    return res;
}

//=== drawing ==================================================================
void map_init(void) {
    font_init();
    state.data = map_data_init();
    const sg_sampler smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .mipmap_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .label = "map-sampler",
    });
    const sg_blend_state blend = {
        .enabled = true,
        .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
        .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        .src_factor_alpha = SG_BLENDFACTOR_ZERO,
        .dst_factor_alpha = SG_BLENDFACTOR_ONE,
    };
    state.sheet_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(sheet_shader_desc(sg_query_backend())),
        .primitive_type = SG_PRIMITIVETYPE_TRIANGLE_STRIP,
        .colors[0].blend = blend,
        .label = "map-sheet-pipeline",
    });
    state.sheet_bind = (sg_bindings){
        .views = { [VIEW_heights_map] = state.data->heights, [VIEW_land_map] = state.data->land },
        .samplers[SMP_map_smp] = smp,
    };
    state.line_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(line_shader_desc(sg_query_backend())),
        .layout = {
            .buffers[0] = { .stride = sizeof(map_line_t), .step_func = SG_VERTEXSTEP_PER_INSTANCE },
            .attrs = {
                [ATTR_line_ends].format = SG_VERTEXFORMAT_FLOAT4,
                [ATTR_line_line] = { .offset = offsetof(map_line_t, width), .format = SG_VERTEXFORMAT_FLOAT2 },
                [ATTR_line_line_color] = {
                    .offset = offsetof(map_line_t, color), .format = SG_VERTEXFORMAT_UBYTE4N,
                },
            },
        },
        .primitive_type = SG_PRIMITIVETYPE_TRIANGLE_STRIP,
        .colors[0].blend = blend,
        .label = "map-line-pipeline",
    });
    state.frame_lines = sg_make_buffer(&(sg_buffer_desc){
        .usage.write_transient = true,
        .size = sizeof(state.lines),
        .label = "map-frame-lines",
    });
}

static void update_area(const map_view_t* view) {
    const float t = smooth(0.0f, 1.0f, state.slide);
    const float hidden = (1.0f - t) * (sapp_widthf() - view->lo.x + SHADOW * view->scale);
    const float frame = FRAME * view->scale;
    state.area.lo = vec2(view->lo.x + hidden + frame, view->lo.y + frame);
    state.area.hi = vec2(view->hi.x + hidden - frame, view->hi.y - frame);
}

void map_update(const map_view_t* view, float dt) {
    state.slide = sat(state.slide + (state.open ? dt : -dt) / SLIDE_TIME);
    if (state.slide == 0.0f) {
        return;
    }
    if (view->scale != state.view.scale) {
        state.zoom = state.zoom_target = state.start_zoom * view->scale;
    }
    state.view = *view;
    update_area(view);
    state.zoom_target = fmaxf(state.zoom_target, min_zoom());
    move_zoom(dt);
    if (state.follow) {
        state.center = view->pos;
    }
    limit_center();
    state.num_lines = state.num_rects = state.num_sites = 0;
    memset(state.parts, 0, sizeof(state.parts));
    begin_part(PART_LABELS);
    add_scale_bar();
    add_churches();
    add_places();
    add_landmarks();
    add_rocks();
    add_kilns();
    for (int i = 0; i < COUNTOF(rivers); i++) {
        add_river(rivers[i].name, vec2(rivers[i].x, rivers[i].z));
    }
    add_numbers();
    end_part(PART_LABELS);
    begin_part(PART_PLAYER);
    add_player();
    end_part(PART_PLAYER);
    repeat_button(dt);
    add_panel();
    add_tooltip();
    sg_write_buffer_transient(&(sg_write_buffer_desc){
        .src.data = { state.lines, (size_t)state.num_lines * sizeof(map_line_t) },
        .dst.buffer = state.frame_lines,
    });
}

static vec4_t tint(uint32_t rgb) {
    return vec4(
        (float)((rgb >> 16) & 0xFF) / 255.0f, (float)((rgb >> 8) & 0xFF) / 255.0f, (float)(rgb & 0xFF) / 255.0f, 1.0f
    );
}

static void draw_lines(sg_buffer buf, map_range_t range, vs_line_params_t params) {
    if (range.num == 0) {
        return;
    }
    params.screen.x = sapp_widthf();
    params.screen.y = sapp_heightf();
    state.line_bind.vertex_buffers[0] = buf;
    state.line_bind.vertex_buffer_offsets[0] = range.first * (int)sizeof(map_line_t);
    sg_apply_bindings(&state.line_bind);
    sg_apply_uniforms(UB_vs_line_params, &SG_RANGE(params));
    sg_draw(0, 4, range.num);
}

static void draw_layer(map_layer_t layer, float min_width, float border, uint32_t rgb) {
    const vec2_t origin = to_screen(vec2(0, 0));
    const bool dashed = layer == MAP_PATHS;
    draw_lines(state.data->lines, state.data->layers[layer], (vs_line_params_t){
        .offset = { origin.x, origin.y, state.zoom, state.view.scale },
        .screen = { .z = min_width, .w = border },
        .style = {
            .x = dashed ? 6.0f : 0.0f, .y = dashed ? 3.0f : 0.0f, .z = dashed || layer == MAP_BUILDINGS ? 0.0f : 1.0f,
        },
        .tint = tint(rgb),
    });
}

static void draw_part(part_t part, float halo) {
    const bool is_box = part == PART_BOX || part == PART_PANEL;
    vs_line_params_t params = {
        .offset = { 0.0f, 0.0f, 1.0f, state.view.scale }, .screen.w = halo, .style.z = is_box ? 0.0f : 1.0f,
    };
    if (halo > 0.0f) {
        params.tint = tint(PAPER);
        draw_lines(state.frame_lines, state.parts[part], params);
    }
    params.screen.w = 0.0f;
    params.tint = vec4(0, 0, 0, 0);
    draw_lines(state.frame_lines, state.parts[part], params);
}

static void draw_sheet(void) {
    const float scale = state.view.scale, z = state.zoom / scale, frame = FRAME * scale, shadow = SHADOW * scale;
    const vec2_t lo = vec2(state.area.lo.x - frame, state.area.lo.y - frame);
    const vec2_t hi = vec2(state.area.hi.x + frame, state.area.hi.y + frame), player = to_screen(state.view.pos);
    const vs_sheet_params_t vs_params = {
        .rect = { lo.x - shadow, lo.y - shadow, hi.x + shadow, hi.y + shadow },
        .vs_screen = { sapp_widthf(), sapp_heightf(), 0.0f, 0.0f },
    };
    const bool near = z > 0.45f;
    const fs_sheet_params_t fs_params = {
        .area = { lo.x, lo.y, hi.x, hi.y },
        .transform = { state.center.x, state.center.y, state.zoom, scale },
        .world = { WORLD_HALF, fmaxf(log2f(1.0f / (state.zoom * MAP_TEXTURE_CELL)), 0.0f), 0.0f, 0.0f },
        .player = { player.x, player.y, state.view.yaw, state.view.half_fov },
        .steps = {
            near ? 5.0f : 10.0f, near ? 10.0f : 20.0f, near ? 50.0f : 100.0f,
            near ? smooth(0.45f, 0.8f, z) : smooth(0.10f, 0.2f, z),
        },
    };
    sg_apply_pipeline(state.sheet_pip);
    sg_apply_bindings(&state.sheet_bind);
    sg_apply_uniforms(UB_vs_sheet_params, &SG_RANGE(vs_params));
    sg_apply_uniforms(UB_fs_sheet_params, &SG_RANGE(fs_params));
    sg_draw(0, 4, 1);
}

void map_draw(void) {
    if (state.slide == 0.0f) {
        return;
    }
    const float w = sapp_widthf(), h = sapp_heightf();
    const vec2_t lo = state.area.lo, size = vm_sub(state.area.hi, state.area.lo);
    sg_apply_viewportf(0.0f, 0.0f, w, h, true);
    draw_sheet();
    sg_apply_scissor_rectf(lo.x, lo.y, size.x, size.y, true);
    sg_apply_pipeline(state.line_pip);
    draw_layer(MAP_STREAMS, 1.1f, 0.5f, 0x3F86B8);
    draw_layer(MAP_STREAMS, 1.1f, 0.0f, 0x86C2E6);
    // all borders first, so that junctions are open
    draw_layer(MAP_PATHS, 1.3f, 0.0f, 0x4A382B);
    draw_layer(MAP_WAYS, 1.3f, 0.7f, 0x5B4636);
    draw_layer(MAP_ROADS, 2.2f, 0.9f, 0x5B4636);
    draw_layer(MAP_MAIN_ROADS, 3.0f, 1.0f, 0x6E3A1C);
    draw_layer(MAP_WAYS, 1.3f, 0.0f, 0xFFFDF4);
    draw_layer(MAP_ROADS, 2.2f, 0.0f, 0xFFE27A);
    draw_layer(MAP_MAIN_ROADS, 3.0f, 0.0f, 0xF29A3F);
    draw_layer(MAP_BUILDINGS, 1.6f, 0.0f, 0x54372F);
    draw_part(PART_LABELS, 1.7f);
    draw_part(PART_PLAYER, 1.4f);
    sg_apply_scissor_rectf(0.0f, 0.0f, w, h, true);
    draw_part(PART_PANEL, 0.0f);
    draw_part(PART_PANEL_TEXT, 0.0f);
    draw_part(PART_BOX, 0.0f);
    draw_part(PART_TEXT, 0.0f);
}
