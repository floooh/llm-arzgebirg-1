// LLM maintained
#include <stdlib.h>
#include "buildings/collision.h"
#include "world/settlement.h"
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
    return type != BUILDING_BRIDGE;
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

// 'x0' and 'x1': the part of the building in local coordinates
static bool push_from_box(vec3_t* pos, float radius, const building_t* b, float x0, float x1) {
    const vec2_t p = to_local(b, pos->x, pos->z);
    const float x = p.x - 0.5f * (x0 + x1), hw = 0.5f * (x1 - x0) + radius, hd = 0.5f * b->d + radius;
    if (fabsf(x) >= hw || fabsf(p.y) >= hd) {
        return false;
    }
    vec2_t q = p;
    if (hw - fabsf(x) < hd - fabsf(p.y)) {
        q.x += (x < 0.0f ? -hw : hw) - x;
    } else {
        q.y = p.y < 0.0f ? -hd : hd;
    }
    const vec2_t w = building_to_world(b, q.x, q.y);
    pos->x = w.x;
    pos->z = w.y;
    return true;
}

// returns true if the position had to be changed
static bool push_once(vec3_t* pos, float radius) {
    bool res = crags_push(pos, radius);
    const int k = cell_index(pos->z) * GRID + cell_index(pos->x);
    for (int i = state.first[k]; i < state.first[k + 1]; i++) {
        const building_t* b = settlement_building(state.items[i]);
        if (!is_solid(b->type) || pos->y > b->pos.y + building_height(b) + 0.5f * fabsf(b->drop)) {
            continue;
        }
        const float hw = 0.5f * b->w;
        if (b->type == BUILDING_GATE) {
            // the passage is open
            res |= push_from_box(pos, radius, b, -hw, -0.5f * GATE_WIDTH);
            res |= push_from_box(pos, radius, b, 0.5f * GATE_WIDTH, hw);
        } else {
            res |= push_from_box(pos, radius, b, -hw, hw);
        }
    }
    return res;
}

bool collision_push(vec3_t* pos, float radius) {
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
    float res = fminf(COLLISION_MAX_DISTANCE, crags_distance(pos));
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
        if (b->type == BUILDING_BRIDGE && b->pos.y <= max_y) {
            const vec2_t p = to_local(b, x, z);
            if (fabsf(p.x) < 0.5f * b->w && fabsf(p.y) < 0.5f * b->d) {
                res = fmaxf(res, b->pos.y);
            }
        }
    }
    return res;
}
