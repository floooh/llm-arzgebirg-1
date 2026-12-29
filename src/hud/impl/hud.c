// LLM maintained
#include <string.h>
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_debugtext.h"
#include "hud/hud.h"
#include "player/attract.h"
#include "hud/impl/labels.h"
#include "hud/ui.h"
#include "app/web.h"
#include "map/map.h"
#include "terrain/terrain.h"
#include "text/lang.h"
#include "text/places.h"
#include "vegetation/vegetation.h"
#include "world/heightmap.h"
#include "world/settlement.h"

#define MARGIN (12.0f)              // around the map

// the font has no space between the lines
static void next_line(float space) {
    sdtx_crlf();
    sdtx_move_y(space);
}

static void text_color(bool shadow, uint8_t r, uint8_t g, uint8_t b) {
    if (shadow) {
        sdtx_color4b(0, 0, 0, 150);
    } else {
        sdtx_color3b(r, g, b);
    }
}

static void draw_text(const hud_t* hud, bool shadow, float top) {
    const player_t* p = hud->player;
    const settings_t* s = hud->settings;
    const camera_t* v = hud->camera;
    const bool map = map_is_open(), hint = s->text && !map && !attract_active();
    // the shadow is one pixel of the font to the right and below
    const float offset = shadow ? 0.125f : 0.0f;
    sdtx_origin(1.5f + offset, top + (map ? LABELS_HEIGHT + 1.0f : 1.5f) + offset);
    sdtx_home();
    if (map) {
        static const char* dirs[NUM_LANGS][8] = {
            { "N", "NE", "E", "SE", "S", "SW", "W", "NW" },
            { "N", "NO", "O", "SO", "S", "SW", "W", "NW" },
        };
        // there's space for 27 characters
        static const char* keys[][NUM_LANGS] = {
            { "Tab   close the map",        "Tab   Karte schließen" },
            { "WASD  walk (Shift: run)",    "WASD  gehen, Shift: rennen" },
            { "Space jump",                 "Leer  springen" },
            { "F     fly (E/Q: up, down)",  "F     fliegen (E/Q: Höhe)" },
            { "N     next place",           "N     nächster Ort" },
            { "T/G   time of day",          "T/G   Tageszeit" },
            { "C     attract mode",         "C     Rundflug" },
            { "H     text on/off",          "H     Text an/aus" },
            { "",                           "" },
            { "Map: drag, mouse wheel,",    "Karte: ziehen, Mausrad," },
            { "double click: go there",     "Doppelklick: dorthin" },
        };
        const int dir = (int)floorf(p->yaw / (0.25f * VECMATH_PI) + 8.5f) & 7;
        const place_t* place = places_nearest(vec2(p->pos.x, p->pos.z));
        text_color(shadow, 255, 236, 190);
        sdtx_puts(place ? places_ascii_name(place->name) : "Miriquidi");
        next_line(0.5f);
        text_color(shadow, 235, 235, 225);
        const int altitude = (int)heightmap_altitude(p->pos.y);
        sdtx_printf(
            "%02d:%02d  %s  %d m", (int)s->hour, (int)(s->hour * 60.0f) % 60, dirs[lang_get()][dir], altitude
        );
        next_line(1.0f);
        for (int i = 0; i < COUNTOF(keys) && !hud->is_touch; i++) {
            sdtx_puts(places_ascii_name(keys[i][lang_get()]));
            next_line(0.4f);
        }
        if (hud->is_touch) {
            sdtx_puts(tr("Tap here to close it", "Zum Schliessen hier tippen"));
        }
        next_line(0.5f);
    }
    if (hint) {
        text_color(shadow, 235, 235, 225);
        sdtx_puts(hud->is_touch ? tr("Tap here for the map", "Hier tippen: Karte") :
                                  tr("Tab   map and help", "Tab   Karte und Hilfe"));
        next_line(1.0f);
    }
    if (s->stats) {
        text_color(shadow, 255, 255, 255);
        sdtx_printf(
            "%.1f ms  chunks: %d  trees: %d  missing: %d", sapp_frame_duration() * 1000.0, terrain_num_drawn(),
            vegetation_num_trees(), hud->missing
        );
        next_line(0.4f);
        sdtx_printf(
            "x: %.1f y: %.1f z: %.1f yaw: %.0f pitch: %.0f", v->eye.x, v->eye.y, v->eye.z, vm_degrees(v->yaw),
            vm_degrees(v->pitch)
        );
    }
}

// in the middle of the screen, 'y' is in characters
static void draw_centered(const char* text, float y, float width, uint8_t r, uint8_t g, uint8_t b, float alpha) {
    // whole pixels, otherwise the letters are blurred
    const float x = roundf(0.5f * (width - 8.0f * (float)strlen(text))) / 8.0f;
    const uint8_t a = (uint8_t)(255.0f * alpha);
    sdtx_origin(0.0f, 0.0f);
    sdtx_pos(x + 0.125f, y + 0.125f);
    sdtx_color4b(0, 0, 0, a);
    sdtx_puts(text);
    sdtx_pos(x, y);
    sdtx_color4b(r, g, b, a);
    sdtx_puts(text);
}

static void draw_attract_text(float width, float height, float top, bool has_stats) {
    float bottom = 4.0f;
    if (width < 50.0f * 8.0f) {
        // smaller letters on a phone, and above the logo and the links
        bottom = 11.5f;
        width *= HUD_TEXT_SCALE;
        height *= HUD_TEXT_SCALE;
        top *= HUD_TEXT_SCALE;
        sdtx_canvas(width, height);
    }
    bottom = floorf(height) / 8.0f - bottom;
    const char* hint = tr("Click or tap to walk here", "Klicken oder tippen: hier losgehen");
    draw_centered(hint, bottom, width, 235, 235, 225, 1.0f);
    camera_t view;
    if (attract_middle(&view)) {
        const places_text_t text = places_describe(view.eye, view.yaw, view.name);
        const float alpha = 1.0f - attract_fade(), y = top + (has_stats ? 5.0f : 1.5f);
        draw_centered(text.where, y, width, 255, 236, 190, alpha);
        draw_centered(text.looking, y + 1.5f, width, 235, 235, 225, alpha);
    }
}

void hud_draw(const hud_t* hud) {
    const float scale = HUD_TEXT_SCALE * sapp_dpi_scale();
    const player_t* p = hud->player;
    const float width = sapp_widthf() / scale, height = sapp_heightf() / scale;
    // in units of characters, below the menu
    const float top = ui_top() / (8.0f * scale);
    if (map_is_open()) {
        labels_draw(&(labels_view_t){
            .pos = vec2(p->pos.x, p->pos.z), .yaw = p->yaw, .pitch = p->pitch,
            .fov = vm_radians(hud->settings->fov), .width = width, .height = height, .top = top,
            .right = WEB_BUTTON_SIZE / (8.0f * HUD_TEXT_SCALE),
        });
    }
    sdtx_canvas(width, height);
    draw_text(hud, true, top);
    draw_text(hud, false, top);
    if (hud->settings->text && attract_active()) {
        draw_attract_text(width, height, top, hud->settings->stats);
    }
    sdtx_draw();
}

bool hud_is_button(float x, float y) {
    const float line = 8.0f * HUD_TEXT_SCALE * sapp_dpi_scale();
    const float height = (map_is_open() ? LABELS_HEIGHT + 6.0f : 4.0f) * line;
    return x < 28.0f * line && y - ui_top() < height;
}

hud_area_t hud_map_area(void) {
    const float scale = sapp_dpi_scale(), margin = MARGIN * scale, w = sapp_widthf(), h = sapp_heightf();
    const float line = 8.0f * HUD_TEXT_SCALE * scale;
    hud_area_t area = {
        .lo = { 28.5f * line, ui_top() + (LABELS_HEIGHT + 0.25f) * line },
        // above the links of the web page
        .hi = { w - margin, h - (IS_WEB ? 50.0f * scale : margin) },
    };
    if (h < 520.0f * scale) {
        area.lo = vec2(0.42f * w, fmaxf(margin, WEB_BUTTON_SIZE * scale));
    } else if (area.hi.x - area.lo.x < 380.0f * scale) {
        area.lo = vec2(margin, area.lo.y + 6.0f * line);
        area.hi.y = h - (IS_WEB ? 100.0f : 46.0f) * scale;
    }
    area.lo.x = fmaxf(area.lo.x, area.hi.x - 1.4f * (area.hi.y - area.lo.y));
    return area;
}
