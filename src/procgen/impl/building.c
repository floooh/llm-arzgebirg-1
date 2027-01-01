// LLM maintained
#include <assert.h>
#include "procgen/building.h"
#include "procgen/impl/house.h"
#include "base/noise.h"

#define FAR (1e6f)                  // no limit for the height of a box

float building_height(const building_t* b) {
    return b->type == BUILDING_TOWNHOUSE ? (float)townhouse_storeys(b) * STOREY_HEIGHT + 0.2f : b->h;
}

//=== bridges ==================================================================
float bridge_height(const building_t* b, float x) {
    const float t = vm_clamp(2.0f * x / b->w, -1.0f, 1.0f);
    return b->style == STYLE_STONE ? b->h * (0.5f + 0.5f * cosf(t * VECMATH_PI)) : 0.0f;
}

bool bridge_has_rails(const building_t* b) {
    return b->d > 1.8f;
}

float stone_bridge_bank(const building_t* b) {
    return 0.5f * b->w - STONE_BANK + 0.3f;
}

//=== ruins ====================================================================
static int add_ruin_box(ruin_wall_t* w, float x0, float x1, float hd, float height) {
    const vec2_t p[4] = { { x0, hd }, { x1, hd }, { x1, -hd }, { x0, -hd } };
    for (int i = 0; i < 4; i++) {
        w[i] = (ruin_wall_t){ .a = p[i], .b = p[(i + 1) & 3], .height = height, .door = -1.0f };
    }
    return 4;
}

int ruin_walls(const building_t* b, ruin_wall_t* w) {
    const float hw = 0.5f * (b->w - RUIN_THICKNESS), hd = 0.5f * (b->d - RUIN_THICKNESS);
    if (b->style == STYLE_PLAIN) {
        return add_ruin_box(w, -hw, hw, hd, b->h);
    }
    if (b->style == STYLE_TOWER) {
        // the altar was in the east, and the entrance in the west
        const int num = add_ruin_box(w, -hw, hw, hd, b->h);
        w[0].windows = w[2].windows = 3;
        w[1].gable = w[3].gable = true;
        w[1].windows = 1;
        w[3].door = 0.5f;
        return num;
    }
    // The stable and the kitchen were made of stone, the living room was made of wood. Only its foundation is left.
    const float split = mix(-0.25f, 0.15f, hash_float(b->seed)) * b->w;
    int num = add_ruin_box(w, split, hw, hd, b->h);
    w[0].door = 0.4f;
    w[0].windows = 1;
    num += add_ruin_box(w + num, -hw, split, hd, 0.45f);
    return num;
}

//=== solid parts ==============================================================
typedef struct {
    building_box_t* boxes;
    int num;
    float bottom, top;              // for all new boxes
} box_list_t;

static void add_box(box_list_t* l, float x0, float z0, float x1, float z1) {
    assert(l->num < BUILDING_MAX_BOXES);
    l->boxes[l->num++] = (building_box_t){
        .lo = vec2(x0, z0), .hi = vec2(x1, z1), .bottom = l->bottom, .top = l->top,
    };
}

// The rails or walls beside the road, and the pier and the banks for somebody in the river.
static void add_bridge(box_list_t* l, const building_t* b) {
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, below = -0.6f;
    const bool stone = b->style == STYLE_STONE;
    if (bridge_has_rails(b)) {
        const float rail = stone ? STONE_PARAPET : 0.16f;
        l->bottom = below;
        l->top = 0.8f;
        add_box(l, -hw, -hd, hw, -hd + rail);
        add_box(l, -hw, hd - rail, hw, hd);
    }
    if (stone) {
        const float bank = stone_bridge_bank(b), hp = 0.5f * STONE_PIER;
        const float cut = hd + 0.8f * STONE_CUTWATER, back = hd + STONE_BUTTRESS;
        l->bottom = -FAR;
        l->top = below;
        add_box(l, -hw, -hd, -bank, hd);
        add_box(l, bank, -hd, hw, hd);
        add_box(l, -hp, b->mirrored ? -cut : -back, hp, b->mirrored ? back : cut);
    }
}

// the rooms of a ruin are open, and a foundation is no obstacle
static void add_ruin(box_list_t* l, const building_t* b) {
    ruin_wall_t walls[RUIN_MAX_WALLS];
    const int num = ruin_walls(b, walls);
    const float t = 0.5f * RUIN_THICKNESS;
    for (int i = 0; i < num; i++) {
        const ruin_wall_t* w = &walls[i];
        if (w->height < 0.8f) {
            continue;
        }
        const float gap = 0.5f * RUIN_DOOR / vm_distance(w->a, w->b);
        const float ends[4] = { 0.0f, w->door - gap, w->door + gap, 1.0f };
        for (int k = 0; k < (w->door < 0.0f ? 1 : 2); k++) {
            const vec2_t a = vm_lerp(w->a, w->b, ends[2 * k]);
            const vec2_t c = vm_lerp(w->a, w->b, w->door < 0.0f ? 1.0f : ends[2 * k + 1]);
            const vec2_t lo = vm_min(a, c), hi = vm_max(a, c);
            add_box(l, lo.x - t, lo.y - t, hi.x + t, hi.y + t);
        }
    }
}

// the walls with the arches, each one has a door in the middle
static void add_cloister(box_list_t* l, const building_t* b) {
    const float x = 0.5f * b->w - CLOISTER_WALK, z = 0.5f * b->d - CLOISTER_WALK, t = 0.5f * CLOISTER_WALL;
    const float dx = 0.5f * (2.0f * x / CLOISTER_BAYS - CLOISTER_PIER);
    const float dz = 0.5f * (2.0f * z / CLOISTER_BAYS - CLOISTER_PIER);
    const float f = 0.5f * cloister_fountain(b), fz = z - 2.0f * f, r = 0.9f * CLOISTER_BASIN;
    for (int i = -1; i <= 1; i += 2) {
        const float s = (float)i;
        for (int k = -1; k <= 1; k += 2) {
            const float lo = k < 0 ? -x : dx, hi = k < 0 ? -dx : x, lo_z = k < 0 ? -z : dz, hi_z = k < 0 ? -dz : z;
            add_box(l, lo, s * z - t, hi, s * z + t);
            add_box(l, s * x - t, lo_z, s * x + t, hi_z);
        }
        add_box(l, s * f - t, fz, s * f + t, z);
    }
    add_box(l, -f, fz - t, f, fz + t);
    add_box(l, -r, fz + f - r, r, fz + f + r);
}

// only the posts, or the pole below the wheel
static void add_gallows(box_list_t* l, const building_t* b) {
    const bool pole = b->style == STYLE_TIMBER;
    for (int i = 0; i < (pole ? 1 : GALLOWS_POSTS); i++) {
        const vec2_t p = pole ? vec2(0.0f, 0.0f) : gallows_post(b, i);
        add_box(l, p.x - 0.15f, p.y - 0.15f, p.x + 0.15f, p.y + 0.15f);
    }
}

static void add_house(box_list_t* l, const building_t* b) {
    building_box_t boxes[HOUSE_MAX_BOXES];
    const int num = house_boxes(b, boxes);
    for (int i = 0; i < num; i++) {
        add_box(l, boxes[i].lo.x, boxes[i].lo.y, boxes[i].hi.x, boxes[i].hi.y);
    }
}

int building_boxes(const building_t* b, building_box_t* boxes) {
    const float hw = 0.5f * b->w, hd = 0.5f * b->d;
    box_list_t l = { .boxes = boxes, .bottom = -FAR, .top = building_height(b) + 0.5f * fabsf(b->drop) };
    if (b->type == BUILDING_GRAVE) {
        // not solid, they are too close to each other to walk between them
    } else if (b->type == BUILDING_BRIDGE) {
        add_bridge(&l, b);
    } else if (b->type == BUILDING_GATE) {
        // the passage is open
        add_box(&l, -hw, -hd, -0.5f * GATE_WIDTH, hd);
        add_box(&l, 0.5f * GATE_WIDTH, -hd, hw, hd);
    } else if (b->type == BUILDING_HALL && b->style == STYLE_PASSAGE) {
        const float x = HALL_PASSAGE * b->w, half = 0.5f * HALL_PASSAGE_WIDTH;
        add_box(&l, -hw, -hd, x - half, hd);
        add_box(&l, x + half, -hd, hw, hd);
    } else if (b->type == BUILDING_ABBEY) {
        const float nave = ABBEY_NAVE * b->d, transept = ABBEY_TRANSEPT * b->d;
        add_box(&l, -hw, -hd, hw, hd);
        add_box(&l, -nave, -transept, nave, transept);
    } else if (b->type == BUILDING_GALLOWS && b->style != STYLE_PLAIN) {
        add_gallows(&l, b);
    } else if (b->type == BUILDING_CLOISTER) {
        add_cloister(&l, b);
    } else if (b->type == BUILDING_RUIN) {
        add_ruin(&l, b);
    } else if (house_has_plan(b->type)) {
        add_house(&l, b);
    } else {
        add_box(&l, -hw, -hd, hw, hd);
    }
    return l.num;
}
