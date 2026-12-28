// LLM maintained
#include <stdlib.h>
#include "world/scatter.h"
#include "world/landcover.h"
#include "world/ground.h"
#include "world/settlement.h"
#include "base/noise.h"

#define SHOCK_DIST (8.0f)
#define DUNG_DIST (7.0f)
#define STONES_DIST (13.0f)
#define MIN_DIST (5.0f)

static struct {
    scatter_t* items;
    int num, cap;
} state;

static void add(scatter_type_t type, float x, float z, float yaw) {
    if (landcover_forest(x, z) > 0.2f || landcover_road(x, z) < 1.5f || landcover_stream(x, z) < 2.0f) {
        return;
    }
    // the map is too coarse for the bends of a creek
    if (landcover_stream(x, z) < 6.0f && ground_info(x, z).shore < 2.0f) {
        return;
    }
    // the rows are too close to each other where they are arranged like a fan
    for (int i = state.num - 1; i >= 0 && state.items[i].z > z - 2.0f * MIN_DIST; i--) {
        const scatter_t* s = &state.items[i];
        if (s->type == type && vm_distance(vec2(s->x, s->z), vec2(x, z)) < MIN_DIST) {
            return;
        }
    }
    if (state.num == state.cap) {
        state.cap = state.cap > 0 ? 2 * state.cap : 4096;
        state.items = realloc(state.items, (size_t)state.cap * sizeof(scatter_t));
    }
    state.items[state.num++] = (scatter_t){
        .x = x, .z = z, .yaw = yaw, .seed = (uint16_t)hash2((int)(x * 10.0f), (int)(z * 10.0f)), .type = (uint8_t)type,
    };
}

// Things in rows: checks if one point of a grid in the coordinates of the farm is in this pixel of the map.
static bool find_in_row(
    const farmland_t* farm, float px, float pz, vec2_t dist, vec2_t offset, float jitter, vec2_t* pos
) {
    const float u = (farm->along - offset.x) / dist.x, v = (farm->across - offset.y) / dist.y;
    const float iu = floorf(u + 0.5f), iv = floorf(v + 0.5f);
    const uint32_t h = hash3((int)iu, (int)iv, farm->place * 2 + (farm->side > 0 ? 1 : 0));
    const float du = (iu - u) * dist.x, dv = (iv - v) * dist.y;
    // 'along' grows in the direction of the street, this is on the left or right side of it
    const float s = farm->side > 0 ? 1.0f : -1.0f;
    const float dx = farm->dir.x * dv - s * farm->dir.y * du, dz = farm->dir.y * dv + s * farm->dir.x * du;
    if (fabsf(dx) > 0.5f * LANDMAP_CELL || fabsf(dz) > 0.5f * LANDMAP_CELL) {
        return false;
    }
    pos->x = px + dx + jitter * (hash_float(h) - 0.5f);
    pos->y = pz + dz + jitter * (hash_float(hash_u32(h)) - 0.5f);
    return true;
}

static void scatter_on_field(land_type_t type, float px, float pz) {
    const farmland_t farm = settlement_farmland(px, pz);
    if (farm.place < 0) {
        return;
    }
    const float yaw = atan2f(farm.dir.x, farm.dir.y);
    const int strip = (int)floorf(farm.along / FARM_WIDTH + (farm.side > 0 ? 0.5f : 0.0f));
    const float kind = hash_float(hash3(strip, (int)(farm.across / 110.0f), farm.place + 700));
    vec2_t pos;
    if (type == LAND_STUBBLE && kind < 0.75f) {
        if (find_in_row(&farm, px, pz, vec2(SHOCK_DIST, SHOCK_DIST), vec2(0.0f, 0.0f), 1.2f, &pos)) {
            add(SCATTER_SHOCK, pos.x, pos.y, yaw);
        }
    } else if ((type == LAND_FALLOW || type == LAND_PLOWED) && kind < 0.3f) {
        if (find_in_row(&farm, px, pz, vec2(DUNG_DIST, DUNG_DIST), vec2(0.0f, 0.0f), 1.6f, &pos)) {
            add(SCATTER_DUNG, pos.x, pos.y, 6.0f * kind);
        }
    }
    if (settlement_place(farm.place)->type == PLACE_FARM) {
        return;
    }
    // between two farms
    const float border = farm.side > 0 ? 0.5f * FARM_WIDTH : 0.0f;
    if (find_in_row(&farm, px, pz, vec2(FARM_WIDTH, STONES_DIST), vec2(border, 0.0f), 2.0f, &pos) &&
        hash_float(hash2((int)pos.x, (int)pos.y)) < 0.35f) {
        add(SCATTER_STONES, pos.x, pos.y, yaw);
    }
}

void scatter_init(void) {
    const uint8_t* control = landcover_maps()->control;
    for (int z = 0; z < LANDMAP_SIZE; z++) {
        for (int x = 0; x < LANDMAP_SIZE; x++) {
            const land_type_t type = (land_type_t)(control[(z * LANDMAP_SIZE + x) * 4 + 1] & 15);
            const float px = ((float)x + 0.5f) * LANDMAP_CELL - WORLD_HALF;
            const float pz = ((float)z + 0.5f) * LANDMAP_CELL - WORLD_HALF;
            if (type >= LAND_RYE && type <= LAND_FALLOW) {
                scatter_on_field(type, px, pz);
            } else if (type == LAND_MEADOW && !((x | z) & 1) && noise2(px * 0.006f, pz * 0.006f, 73) > 0.05f) {
                const uint32_t h = hash2(x, z);
                if (hash_float(h) < 0.7f) {
                    const float dx = 3.0f * hash_float(hash_u32(h)), dz = 3.0f * hash_float(hash_u32(h + 1));
                    add(SCATTER_HAYCOCK, px + dx, pz + dz, 6.0f * hash_float(h));
                }
            }
        }
    }
}

int scatter_num(void) {
    return state.num;
}

const scatter_t* scatter_get(int index) {
    return &state.items[index];
}
