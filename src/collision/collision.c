// LLM maintained
#include <stdlib.h>
#include "collision/collision.h"
#include "vegetation/vegetation.h"
#include "world/house.h"
#include "world/crags.h"
#include "world/ground.h"

#define GRID (320)
#define CELL (WORLD_SIZE / GRID)
#define ROOF_OVERHANG (0.7f)

static struct {
    int first[GRID * GRID + 1];     // into 'items'
    int* items;
} state;

static int cell_index(float v) {
    return clampi((int)((v + WORLD_HALF) / CELL), 0, GRID - 1);
}

static bool is_solid(building_type_t type) {
    // graves are too close to each other to walk between them
    return type != BUILDING_BRIDGE && type != BUILDING_GRAVE;
}

// buildings are in all cells where they matter for collision_distance()
static float reach(const building_t* b) {
    return 0.5f * sqrtf(b->w * b->w + b->d * b->d) + ROOF_OVERHANG + COLLISION_MAX_DISTANCE;
}

void collision_init(void) {
    // first count the items in each cell, then fill them in
    static int count[GRID * GRID];
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < settlement_num_buildings(); i++) {
            const building_t* b = settlement_building(i);
            const float r = reach(b);
            for (int z = cell_index(b->pos.z - r); z <= cell_index(b->pos.z + r); z++) {
                for (int x = cell_index(b->pos.x - r); x <= cell_index(b->pos.x + r); x++) {
                    const int k = z * GRID + x;
                    if (pass == 1) {
                        state.items[state.first[k] + --count[k]] = i;
                    } else {
                        count[k]++;
                    }
                }
            }
        }
        if (pass == 0) {
            for (int k = 0; k < GRID * GRID; k++) {
                state.first[k + 1] = state.first[k] + count[k];
            }
            state.items = malloc((size_t)(state.first[GRID * GRID] + 1) * sizeof(int));
        }
    }
}

static vec2_t to_local(const building_t* b, float x, float z) {
    const float c = cosf(b->yaw), s = sinf(b->yaw), dx = x - b->pos.x, dz = z - b->pos.z;
    return vec2(dx * c - dz * s, dx * s + dz * c);
}

// 'lo' and 'hi': a box in local coordinates
static bool push_from_box(vec3_t* pos, float radius, const building_t* b, vec2_t lo, vec2_t hi) {
    const vec2_t p = to_local(b, pos->x, pos->z);
    const float x = p.x - 0.5f * (lo.x + hi.x), hw = 0.5f * (hi.x - lo.x) + radius;
    const float z = p.y - 0.5f * (lo.y + hi.y), hd = 0.5f * (hi.y - lo.y) + radius;
    if (fabsf(x) >= hw || fabsf(z) >= hd) {
        return false;
    }
    vec2_t q = p;
    if (hw - fabsf(x) < hd - fabsf(z)) {
        q.x += (x < 0.0f ? -hw : hw) - x;
    } else {
        q.y += (z < 0.0f ? -hd : hd) - z;
    }
    const vec2_t w = building_to_world(b, q.x, q.y);
    pos->x = w.x;
    pos->z = w.y;
    return true;
}

// the rooms of a ruin are open, and a foundation is no obstacle
static bool push_from_ruin(vec3_t* pos, float radius, const building_t* b) {
    ruin_wall_t walls[RUIN_MAX_WALLS];
    const int num = ruin_walls(b, walls);
    const float t = 0.5f * RUIN_THICKNESS;
    bool res = false;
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
            res |= push_from_box(pos, radius, b, vec2(lo.x - t, lo.y - t), vec2(hi.x + t, hi.y + t));
        }
    }
    return res;
}

// The rails or walls beside the road, and the pier and the banks for somebody in the river.
static bool push_from_bridge(vec3_t* pos, float radius, const building_t* b) {
    const float hw = 0.5f * b->w, hd = 0.5f * b->d;
    const float y = pos->y - b->pos.y - bridge_height(b, to_local(b, pos->x, pos->z).x);
    const bool stone = b->style == STYLE_STONE;
    bool res = false;
    if (y > -0.6f) {
        const float rail = stone ? STONE_PARAPET : 0.16f;
        if (y < 0.8f && bridge_has_rails(b)) {
            res |= push_from_box(pos, radius, b, vec2(-hw, -hd), vec2(hw, -hd + rail));
            res |= push_from_box(pos, radius, b, vec2(-hw, hd - rail), vec2(hw, hd));
        }
    } else if (stone) {
        const float bank = stone_bridge_bank(b), hp = 0.5f * STONE_PIER, cut = hd + 0.8f * STONE_CUTWATER;
        res |= push_from_box(pos, radius, b, vec2(-hw, -hd), vec2(-bank, hd));
        res |= push_from_box(pos, radius, b, vec2(bank, -hd), vec2(hw, hd));
        res |= push_from_box(pos, radius, b, vec2(-hp, b->mirrored ? -cut : -hd), vec2(hp, b->mirrored ? hd : cut));
    }
    return res;
}

// the walls with the arches, each one has a door in the middle
static bool push_from_cloister(vec3_t* pos, float radius, const building_t* b) {
    const float x = 0.5f * b->w - CLOISTER_WALK, z = 0.5f * b->d - CLOISTER_WALK, t = 0.5f * CLOISTER_WALL;
    const float dx = 0.5f * (2.0f * x / CLOISTER_BAYS - CLOISTER_PIER);
    const float dz = 0.5f * (2.0f * z / CLOISTER_BAYS - CLOISTER_PIER);
    const float f = 0.5f * CLOISTER_FOUNTAIN, fz = z - CLOISTER_FOUNTAIN, r = 0.9f * CLOISTER_BASIN;
    bool res = false;
    for (int i = -1; i <= 1; i += 2) {
        const float s = (float)i;
        for (int k = -1; k <= 1; k += 2) {
            const float lo = k < 0 ? -x : dx, hi = k < 0 ? -dx : x, lo_z = k < 0 ? -z : dz, hi_z = k < 0 ? -dz : z;
            res |= push_from_box(pos, radius, b, vec2(lo, s * z - t), vec2(hi, s * z + t));
            res |= push_from_box(pos, radius, b, vec2(s * x - t, lo_z), vec2(s * x + t, hi_z));
        }
        res |= push_from_box(pos, radius, b, vec2(s * f - t, fz), vec2(s * f + t, z));
    }
    res |= push_from_box(pos, radius, b, vec2(-f, fz - t), vec2(f, fz + t));
    res |= push_from_box(pos, radius, b, vec2(-r, fz + f - r), vec2(r, fz + f + r));
    return res;
}

// returns true if the position had to be changed
static bool push_once(vec3_t* pos, float radius) {
    bool res = crags_push(pos, radius);
    const int k = cell_index(pos->z) * GRID + cell_index(pos->x);
    for (int i = state.first[k]; i < state.first[k + 1]; i++) {
        const building_t* b = settlement_building(state.items[i]);
        if (b->type == BUILDING_BRIDGE) {
            res |= push_from_bridge(pos, radius, b);
            continue;
        }
        if (!is_solid(b->type) || pos->y > b->pos.y + building_height(b) + 0.5f * fabsf(b->drop)) {
            continue;
        }
        const float hw = 0.5f * b->w, hd = 0.5f * b->d;
        if (b->type == BUILDING_GATE) {
            // the passage is open
            res |= push_from_box(pos, radius, b, vec2(-hw, -hd), vec2(-0.5f * GATE_WIDTH, hd));
            res |= push_from_box(pos, radius, b, vec2(0.5f * GATE_WIDTH, -hd), vec2(hw, hd));
        } else if (b->type == BUILDING_GALLOWS && b->style != STYLE_PLAIN) {
            // only the posts, or the pole below the wheel
            for (int j = 0; j < (b->style == STYLE_TIMBER ? 1 : GALLOWS_POSTS); j++) {
                const vec2_t p = b->style == STYLE_TIMBER ? vec2(0.0f, 0.0f) : gallows_post(b, j);
                res |= push_from_box(pos, radius, b, vec2(p.x - 0.15f, p.y - 0.15f), vec2(p.x + 0.15f, p.y + 0.15f));
            }
        } else if (b->type == BUILDING_CLOISTER) {
            res |= push_from_cloister(pos, radius, b);
        } else if (b->type == BUILDING_RUIN) {
            res |= push_from_ruin(pos, radius, b);
        } else if (house_has_plan(b->type)) {
            house_box_t boxes[HOUSE_MAX_BOXES];
            const int num = house_boxes(b, boxes);
            for (int j = 0; j < num; j++) {
                res |= push_from_box(pos, radius, b, boxes[j].lo, boxes[j].hi);
            }
        } else {
            res |= push_from_box(pos, radius, b, vec2(-hw, -hd), vec2(hw, hd));
        }
    }
    return res;
}

bool collision_push(vec3_t* pos, float radius) {
    // Only once: with trees in the loop, the player could get stuck between a trunk and a wall.
    vegetation_push(pos, radius);
    // a wall can push the player into another one
    for (int i = 0; i < 4; i++) {
        if (!push_once(pos, radius)) {
            return true;
        }
    }
    // slightly smaller, because of rounding errors
    vec3_t test = *pos;
    return !push_once(&test, radius - 0.02f);
}

float collision_distance(vec3_t pos) {
    float res = fminf(vegetation_distance(pos, COLLISION_MAX_DISTANCE), crags_distance(pos));
    const int k = cell_index(pos.z) * GRID + cell_index(pos.x);
    for (int i = state.first[k]; i < state.first[k + 1]; i++) {
        const building_t* b = settlement_building(state.items[i]);
        const vec2_t p = to_local(b, pos.x, pos.z);
        const float h = building_height(b), over = h > 2.0f ? ROOF_OVERHANG : 0.1f;
        // the roof or spire isn't a part of the height
        const float top = b->pos.y + h + 0.5f * fabsf(b->drop) + (h > 2.0f ? 1.5f * fmaxf(b->w, b->d) : 0.5f);
        const float dx = fmaxf(fabsf(p.x) - 0.5f * b->w - over, 0.0f);
        const float dz = fmaxf(fabsf(p.y) - 0.5f * b->d - over, 0.0f);
        const float dy = fmaxf(pos.y - top, 0.0f);
        res = fminf(res, sqrtf(dx * dx + dy * dy + dz * dz));
    }
    return res;
}

float collision_floor(float x, float z, float max_y) {
    float res = crags_top(x, z, ground_height(x, z), max_y);
    const int k = cell_index(z) * GRID + cell_index(x);
    for (int i = state.first[k]; i < state.first[k + 1]; i++) {
        const building_t* b = settlement_building(state.items[i]);
        if (b->type == BUILDING_BRIDGE) {
            const vec2_t p = to_local(b, x, z);
            const float y = b->pos.y + bridge_height(b, p.x);
            if (fabsf(p.x) < 0.5f * b->w && fabsf(p.y) < 0.5f * b->d && y <= max_y) {
                res = fmaxf(res, y);
            }
        }
    }
    return res;
}
