// LLM maintained
#include <stdio.h>
#include <string.h>
#include "sokol_gfx.h"
#include "sokol_debugtext.h"
#include "app/lang.h"
#include "app/places.h"
#include "world/ground.h"

#define MAX_LABELS (64)
#define NUM_ROWS (5)
#define ROW_HEIGHT (1.3f)
#define LABEL_GAP (1.5f)
#define CHAR_SIZE (8.0f)

typedef struct {
    const place_t* place;
    float dist, angle;      // angle: 0 is north
    float width;            // as an angle
    int row;
    float left;             // position on the screen
    bool drawn;
    char text[48];
} label_t;

const char* places_ascii_name(const char* name) {
    static char buf[64];
    int num = 0;
    for (const uint8_t* s = (const uint8_t*)name; *s && num < (int)sizeof(buf) - 3; s++) {
        if (*s == 0xC3) {
            s++;
            const char* r = "ss";
            switch (*s) {
                case 0xA4: r = "ae"; break;
                case 0xB6: r = "oe"; break;
                case 0xBC: r = "ue"; break;
                case 0x84: r = "Ae"; break;
                case 0x96: r = "Oe"; break;
                case 0x9C: r = "Ue"; break;
                default: break;
            }
            buf[num++] = r[0];
            buf[num++] = r[1];
        } else {
            buf[num++] = (char)*s;
        }
    }
    buf[num] = 0;
    return buf;
}

int places_find(const char* name) {
    for (int i = 0; i < settlement_num_places(); i++) {
        if (0 == strcmp(places_ascii_name(settlement_place(i)->name), name)) {
            return i;
        }
    }
    return -1;
}

const place_t* places_nearest(vec2_t pos) {
    const place_t* best = 0;
    float best_dist = 1e6f;
    for (int i = 0; i < settlement_num_places(); i++) {
        const place_t* p = settlement_place(i);
        const float d = vm_distance(p->pos, pos);
        const float radius = p->type == PLACE_MOUNTAIN ? 120.0f : 420.0f;
        if (d < radius && d < best_dist) {
            best_dist = d;
            best = p;
        }
    }
    return best;
}

// "north", or "Norden" in German
static const char* direction_name(float angle) {
    static const char* names[8][NUM_LANGS] = {
        { "north", "Norden" }, { "north-east", "Nordosten" }, { "east", "Osten" }, { "south-east", "Südosten" },
        { "south", "Süden" }, { "south-west", "Südwesten" }, { "west", "Westen" }, { "north-west", "Nordwesten" },
    };
    return names[(int)floorf(angle / (0.25f * VECMATH_PI) + 16.5f) & 7][lang_get()];
}

// "north of Raschau", or "nördlich von Raschau" in German
static void direction_from(float angle, const place_t* place, char* text, size_t size) {
    static const char* dirs[8] = {
        "nördlich", "nordöstlich", "östlich", "südöstlich", "südlich", "südwestlich", "westlich", "nordwestlich",
    };
    // towns and villages have no article, everything else does
    static const struct { const char *name, *text; } articles[] = {
        { "Kloster Grünhain", "vom Kloster Grünhain" },
        { "Altes Vorwerk", "vom Alten Vorwerk" },
        { "Wüstung Crandorf", "von der Wüstung Crandorf" },
        { "Hammer Erla", "vom Hammer Erla" },
        { "Raschauer Hammer", "vom Raschauer Hammer" },
        { "Schmelzhütte am Glasberg", "von der Schmelzhütte am Glasberg" },
        { "Zeche Roter Berg", "von der Zeche Roter Berg" },
        { "Zeche Fürstenberg", "von der Zeche Fürstenberg" },
        { "Zechen bei Bernsbach", "von den Zechen bei Bernsbach" },
        { "Scheibenberg", "vom Scheibenberg" },
        { "Spiegelwald", "vom Spiegelwald" },
        { "Hoher Hahn", "vom Hohen Hahn" },
        { "Hohe Henne", "von der Hohen Henne" },
        { "Morgenleithe", "von der Morgenleithe" },
        { "Großer Hemmberg", "vom Großen Hemmberg" },
        { "Ochsenkopf", "vom Ochsenkopf" },
        { "Schatzenstein", "vom Schatzenstein" },
        { "Katzenstein", "vom Katzenstein" },
    };
    if (lang_get() == LANG_EN) {
        snprintf(text, size, "%s of %s", direction_name(angle), place->name);
        return;
    }
    const char* dir = dirs[(int)floorf(angle / (0.25f * VECMATH_PI) + 16.5f) & 7];
    for (int i = 0; i < COUNTOF(articles); i++) {
        if (0 == strcmp(articles[i].name, place->name)) {
            snprintf(text, size, "%s %s", dir, articles[i].text);
            return;
        }
    }
    snprintf(text, size, "%s von %s", dir, place->name);
}

// "1.2 km", or "1,2 km" in German
static void distance_text(float meters, char* text, size_t size) {
    const int d = (int)roundf(meters * 0.01f);
    snprintf(text, size, "%d%s%d km", d / 10, tr(".", ","), d % 10);
}

void places_locate(vec2_t pos, char* text, size_t size) {
    const place_t* here = places_nearest(pos);
    if (here) {
        snprintf(text, size, "%s", here->name);
        return;
    }
    const place_t* best = settlement_place(0);
    for (int i = 0; i < settlement_num_places(); i++) {
        const place_t* p = settlement_place(i);
        best = vm_distancesq(p->pos, pos) < vm_distancesq(best->pos, pos) ? p : best;
    }
    const vec2_t d = vm_sub(pos, best->pos);
    char dist[16], dir[64];
    distance_text(vm_length(d), dist, sizeof(dist));
    direction_from(atan2f(d.x, -d.y), best, dir, sizeof(dir));
    snprintf(text, size, "%s %s", dist, dir);
}

// how far away a place is still shown, 0: never
static float max_dist(place_type_t type) {
    switch (type) {
        case PLACE_TOWN: return 6000.0f;
        case PLACE_VILLAGE: return 4000.0f;
        case PLACE_MOUNTAIN: return 1e6f;
        default: return 0.0f;
    }
}

// Towns and mountains are the best landmarks, they are more important than a village behind the next hill.
static float priority(const label_t* l) {
    switch (l->place->type) {
        case PLACE_TOWN: return l->dist - 2e5f;
        case PLACE_MOUNTAIN: return l->dist - 1e5f;
        default: return l->dist;
    }
}

// the most important label is the first one
static int collect(vec2_t pos, float chars_per_radian, label_t* labels) {
    int num = 0;
    for (int i = 0; i < settlement_num_places() && num < MAX_LABELS; i++) {
        const place_t* p = settlement_place(i);
        const vec2_t d = vm_sub(p->pos, pos);
        const float dist = vm_length(d);
        if (dist > max_dist(p->type) || dist < 100.0f) {
            continue;
        }
        label_t label = { .place = p, .dist = dist, .angle = atan2f(d.x, -d.y), .row = -1 };
        const char* name = places_ascii_name(p->name);
        char km[16];
        distance_text(dist, km, sizeof(km));
        const int len = snprintf(label.text, sizeof(label.text), "%s %s", name, km);
        label.width = ((float)len + LABEL_GAP) / chars_per_radian;
        int k = num++;
        for (; k > 0 && priority(&labels[k - 1]) > priority(&label); k--) {
            labels[k] = labels[k - 1];
        }
        labels[k] = label;
    }
    return num;
}

// The rows are chosen for the full circle, so that the labels don't jump when the player looks around.
static void choose_rows(label_t* labels, int num) {
    for (int i = 0; i < num; i++) {
        for (int row = 0; row < NUM_ROWS && labels[i].row < 0; row++) {
            bool is_free = true;
            for (int j = 0; j < i && is_free; j++) {
                const float d = fabsf(wrap_angle(labels[i].angle - labels[j].angle));
                is_free = labels[j].row != row || d > 0.5f * (labels[i].width + labels[j].width);
            }
            if (is_free) {
                labels[i].row = row;
            }
        }
    }
}

// letters are only sharp at whole pixels
static float pixel(float x) {
    return roundf(x * CHAR_SIZE) / CHAR_SIZE;
}

void places_draw(const places_view_t* view) {
    static label_t labels[MAX_LABELS];
    const float columns = view->width / CHAR_SIZE;
    // the projection of a point at the horizon
    const float scale = 0.5f * columns * view->height / (view->width * tanf(0.5f * view->fov));
    const int num = collect(view->pos, scale, labels);
    choose_rows(labels, num);
    sdtx_canvas(view->width, view->height);
    sdtx_origin(0.0f, 0.0f);
    for (int i = 0; i < num; i++) {
        label_t* l = &labels[i];
        const float a = wrap_angle(l->angle - view->yaw);
        if (l->row < 0 || fabsf(a) > 1.4f) {
            continue;
        }
        const float x = 0.5f * columns + scale * tanf(a) / fmaxf(cosf(view->pitch), 0.3f);
        const float len = (float)strlen(l->text);
        if (x < 0.0f || x > columns || len > columns - 1.0f) {
            continue;
        }
        // at the border, the text moves inwards, but not over another one
        const float left = pixel(vm_clamp(x - 0.5f * len, 0.5f, columns - view->right - len - 0.5f));
        bool is_free = true;
        for (int j = 0; j < i && is_free; j++) {
            const label_t* o = &labels[j];
            is_free = !o->drawn || o->row != l->row || left > o->left + (float)strlen(o->text) || left + len < o->left;
        }
        if (!is_free) {
            continue;
        }
        l->left = left;
        l->drawn = true;
        const float y = pixel(view->top + 0.6f + ROW_HEIGHT * (float)l->row);
        const uint8_t alpha = (uint8_t)mix(255.0f, 205.0f, sat(l->dist / 6000.0f));
        // the shadow makes it readable in front of clouds
        sdtx_pos(left + 1.0f / CHAR_SIZE, y + 1.0f / CHAR_SIZE);
        sdtx_color4b(0, 0, 0, alpha);
        sdtx_puts(l->text);
        sdtx_pos(left, y);
        switch (l->place->type) {
            case PLACE_TOWN: sdtx_color4b(255, 214, 120, alpha); break;
            case PLACE_MOUNTAIN: sdtx_color4b(190, 255, 170, alpha); break;
            default: sdtx_color4b(255, 255, 245, alpha); break;
        }
        sdtx_puts(l->text);
    }
}

static void describe_view(float yaw, const place_t* target, places_text_t* text) {
    char buf[64];
    if (target) {
        const char* format = tr("Looking %s towards %s", "Blick nach %s, Richtung %s");
        snprintf(buf, sizeof(buf), format, direction_name(yaw), target->name);
    } else {
        snprintf(buf, sizeof(buf), tr("Looking %s", "Blick nach %s"), direction_name(yaw));
    }
    snprintf(text->looking, sizeof(text->looking), "%s", places_ascii_name(buf));
}

places_text_t places_describe(vec3_t eye, float yaw, const char* landmark) {
    places_text_t res = { 0 };
    if (landmark) {
        snprintf(res.where, sizeof(res.where), "%s", places_ascii_name(landmark));
        describe_view(yaw, 0, &res);
        return res;
    }
    const vec2_t pos = vec2(eye.x, eye.z);
    const place_t *here = places_nearest(pos), *near = here, *target = 0;
    float near_dist = 1e6f, best = 1e6f;
    for (int i = 0; i < settlement_num_places() && !here; i++) {
        const place_t* p = settlement_place(i);
        const float dist = vm_distance(p->pos, pos);
        if (max_dist(p->type) > 0.0f && dist < near_dist) {
            near_dist = dist;
            near = p;
        }
    }
    for (int i = 0; i < settlement_num_places(); i++) {
        const place_t* p = settlement_place(i);
        const vec2_t d = vm_sub(p->pos, pos);
        const float dist = vm_length(d), off = fabsf(wrap_angle(atan2f(d.x, -d.y) - yaw));
        if (p == near || dist > max_dist(p->type) || off > vm_radians(28.0f)) {
            continue;
        }
        // something close to the middle of the picture, towns and mountains are better known than villages
        const float a = off / vm_radians(9.0f);
        const float score = dist * (1.0f + a * a) * (p->type == PLACE_VILLAGE ? 1.5f : 1.0f);
        if (score < best) {
            best = score;
            target = p;
        }
    }
    if (here) {
        const float height = eye.y - ground_height(eye.x, eye.z);
        const char* prefix = height > 40.0f ? "Above " : (here->type == PLACE_MOUNTAIN ? "On " : "At ");
        // in German, this would need the right article for each name
        prefix = tr(prefix, "");
        snprintf(res.where, sizeof(res.where), "%s%s", prefix, places_ascii_name(here->name));
    } else if (near) {
        char dir[64];
        direction_from(atan2f(pos.x - near->pos.x, near->pos.y - pos.y), near, dir, sizeof(dir));
        snprintf(res.where, sizeof(res.where), "%s", places_ascii_name(dir));
        res.where[0] = (char)(res.where[0] - 'a' + 'A');
    }
    describe_view(yaw, target, &res);
    return res;
}
