// LLM maintained
#include <stdio.h>
#include <string.h>
#include "sokol_gfx.h"
#include "sokol_debugtext.h"
#include "app/places.h"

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
            const char* r = *s == 0xBC ? "ue" : (*s == 0xB6 ? "oe" : (*s == 0xA4 ? "ae" : "ss"));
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
        const int len = snprintf(label.text, sizeof(label.text), "%s %.1f km", name, (double)(dist * 0.001f));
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
        const float left = pixel(vm_clamp(x - 0.5f * len, 0.5f, columns - len - 0.5f));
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
