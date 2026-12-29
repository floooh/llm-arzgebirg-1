// LLM maintained
#include <stdlib.h>
#include "collision/collision.h"
#include "vegetation/vegetation.h"
#include "world/world.h"
#include "world/ground.h"
#include "world/settlement.h"
#include "procgen/building.h"
#include "world/crags.h"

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

// buildings are in all cells where they matter for collision_distance()
static float reach(const building_t* b) {
    return 0.5f * sqrtf(b->w * b->w + b->d * b->d) + ROOF_OVERHANG + COLLISION_MAX_DISTANCE;
}

void collision_init(void) {
    // first count the items in each cell, then fill them in
    static int count[GRID * GRID];
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < settlement_num_buildings(); i++) {
            const placed_building_t* placed = settlement_building(i);
            const vec3_t p = placed->pos;
            const float r = reach(&placed->building);
            for (int z = cell_index(p.z - r); z <= cell_index(p.z + r); z++) {
                for (int x = cell_index(p.x - r); x <= cell_index(p.x + r); x++) {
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

static bool push_from_box(vec3_t* pos, float radius, const placed_building_t* placed, const building_box_t* box) {
    const vec2_t lo = box->lo, hi = box->hi;
    const vec2_t p = placed_to_local(placed, pos->x, pos->z);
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
    const vec2_t w = placed_to_world(placed, q.x, q.y);
    pos->x = w.x;
    pos->z = w.y;
    return true;
}

// returns true if the position had to be changed
static bool push_once(vec3_t* pos, float radius) {
    bool res = crags_push(pos, radius);
    const int k = cell_index(pos->z) * GRID + cell_index(pos->x);
    for (int i = state.first[k]; i < state.first[k + 1]; i++) {
        const placed_building_t* placed = settlement_building(state.items[i]);
        const building_t* b = &placed->building;
        float y = pos->y - placed->pos.y;
        if (b->type == BUILDING_BRIDGE) {
            y -= bridge_height(b, placed_to_local(placed, pos->x, pos->z).x);
        }
        building_box_t boxes[BUILDING_MAX_BOXES];
        const int num = building_boxes(b, boxes);
        for (int j = 0; j < num; j++) {
            if (y > boxes[j].bottom && y <= boxes[j].top) {
                res |= push_from_box(pos, radius, placed, &boxes[j]);
            }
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
        const placed_building_t* placed = settlement_building(state.items[i]);
        const building_t* b = &placed->building;
        const vec2_t p = placed_to_local(placed, pos.x, pos.z);
        const float h = building_height(b), over = h > 2.0f ? ROOF_OVERHANG : 0.1f;
        // the roof or spire isn't a part of the height
        const float top = placed->pos.y + h + 0.5f * fabsf(b->drop) + (h > 2.0f ? 1.5f * fmaxf(b->w, b->d) : 0.5f);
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
        const placed_building_t* placed = settlement_building(state.items[i]);
        const building_t* b = &placed->building;
        if (b->type == BUILDING_BRIDGE) {
            const vec2_t p = placed_to_local(placed, x, z);
            const float y = placed->pos.y + bridge_height(b, p.x);
            if (fabsf(p.x) < 0.5f * b->w && fabsf(p.y) < 0.5f * b->d && y <= max_y) {
                res = fmaxf(res, y);
            }
        }
    }
    return res;
}
