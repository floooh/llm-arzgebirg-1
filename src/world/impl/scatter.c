// LLM maintained
#include <assert.h>
#include "world/scatter.h"
#include "procgen/prop.h"
#include "world/impl/scatter_internal.h"
#include "world/world.h"
#include "world/ground.h"
#include "world/settlement.h"
#include "world/landcover.h"
#include "world/impl/settlement_internal.h"
#include "base/noise.h"

#define SHOCK_DIST (8.0f)
#define DUNG_DIST (7.0f)
#define STONES_DIST (13.0f)
#define MIN_DIST (5.0f)
#define MIN_HAY_DIST (3.2f)
#define MIN_BANK_DIST (0.6f * PROP_BANK_LENGTH)
#define MAX_ITEMS (64 * 1024)

static struct {
    scatter_t items[MAX_ITEMS];
    int num;
} state;

static void add(prop_type_t type, float x, float z, float yaw) {
    const land_info_t land = landcover_info(x, z);
    if (land.forest > 0.2f || land.road < 1.5f || land.stream < 2.0f) {
        return;
    }
    // the map is too coarse for the bends of a creek
    if (land.stream < 6.0f && ground_info(x, z).shore < 2.0f) {
        return;
    }
    // the rows are too close to each other where they are arranged like a fan
    const float min_dist = type == PROP_HAYCOCK ? MIN_HAY_DIST : (type == PROP_BANK ? MIN_BANK_DIST : MIN_DIST);
    for (int i = state.num - 1; i >= 0 && state.items[i].z > z - 2.0f * MIN_DIST; i--) {
        const scatter_t* s = &state.items[i];
        if (s->type == type && vm_distance(vec2(s->x, s->z), vec2(x, z)) < min_dist) {
            return;
        }
    }
    assert(state.num < MAX_ITEMS);
    state.items[state.num++] = (scatter_t){
        .x = x, .z = z, .yaw = yaw, .seed = (uint16_t)hash2((int)(x * 10.0f), (int)(z * 10.0f)), .type = (uint8_t)type,
    };
}

// Things in rows: checks if one point of a grid in the coordinates of the farm is in this pixel of the map.
static bool find_in_row(
    const farmland_t* farm, float px, float pz, vec2_t dist, vec2_t offset, float jitter, vec2_t* pos
) {
    const float u = (farm->along - offset.x) / dist.x, iu = floorf(u + 0.5f);
    // each row starts somewhere else, otherwise it would be a grid
    const float start = hash_float(hash3((int)iu, farm->place, 79));
    const float v = (farm->across - offset.y) / dist.y + start, iv = floorf(v + 0.5f);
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
        if (find_in_row(&farm, px, pz, vec2(SHOCK_DIST, SHOCK_DIST), vec2(0.0f, 0.0f), 2.8f, &pos) &&
            hash_float(hash3((int)pos.x, (int)pos.y, 78)) < 0.86f) {
            add(PROP_SHOCK, pos.x, pos.y, yaw);
        }
    } else if ((type == LAND_FALLOW || type == LAND_PLOWED) && kind < 0.3f) {
        if (find_in_row(&farm, px, pz, vec2(DUNG_DIST, DUNG_DIST), vec2(0.0f, 0.0f), 1.6f, &pos)) {
            add(PROP_DUNG, pos.x, pos.y, 6.0f * kind);
        }
    }
    if (settlement_is_estate(settlement_plan(farm.place))) {
        return;
    }
    if (farmland_bank(&farm, (int)roundf(farmland_strip(&farm, px, pz))) > 0.0f) {
        return;
    }
    // between two farms
    const float border = farm.side > 0 ? 0.5f * FARM_WIDTH : 0.0f;
    if (find_in_row(&farm, px, pz, vec2(FARM_WIDTH, STONES_DIST), vec2(border, 0.0f), 2.0f, &pos) &&
        hash_float(hash2((int)pos.x, (int)pos.y)) < 0.35f) {
        add(PROP_STONES, pos.x, pos.y, yaw);
    }
}

// Hay is raked together where it lies, and put on a heap when there's enough of it. So the distance is different
// everywhere, small heaps are close to each other, and parts of a meadow are already empty.
static void scatter_hay(int x, int z, float px, float pz) {
    if (noise2(px * 0.006f, pz * 0.006f, 73) < 0.05f) {
        return;
    }
    const float grass = noise2(px * 0.021f, pz * 0.021f, 75), gone = noise2(px * 0.013f, pz * 0.013f, 76);
    const uint32_t h = hash3(x, z, 77);
    if (hash_float(h) > (0.10f + 0.16f * smooth(-0.5f, 0.5f, grass)) * smooth(-0.35f, -0.05f, gone)) {
        return;
    }
    // anywhere in this pixel of the map
    const float dx = LANDMAP_CELL * (hash_float(hash_u32(h)) - 0.5f);
    const float dz = LANDMAP_CELL * (hash_float(hash_u32(h + 1)) - 0.5f);
    add(PROP_HAYCOCK, px + dx, pz + dz, 6.28f * hash_float(hash_u32(h + 2)));
}

// The long banks of stones between two farms. The ground below them is higher, see add_field_lines() in settlement.c.
static void scatter_bank(float px, float pz) {
    const farmland_t farm = settlement_farmland(px, pz);
    if (farm.place < 0) {
        return;
    }
    const float strip = farmland_strip(&farm, px, pz), border = roundf(strip), du = (border - strip) * FARM_WIDTH;
    if (fabsf(du) > LANDMAP_CELL || farmland_bank(&farm, (int)border) < 0.25f) {
        return;
    }
    // A pixel of the map is longer than one part of the bank, so up to three of them are in it. The same position can
    // come from two pixels, add() removes the second one.
    const float s = farm.side > 0 ? 1.0f : -1.0f, v = roundf(farm.across / PROP_BANK_LENGTH);
    for (int i = -1; i <= 1; i++) {
        const float dv = (v + (float)i) * PROP_BANK_LENGTH - farm.across;
        const float dx = farm.dir.x * dv - s * farm.dir.y * du, dz = farm.dir.y * dv + s * farm.dir.x * du;
        if (fabsf(dx) < 0.55f * LANDMAP_CELL && fabsf(dz) < 0.55f * LANDMAP_CELL) {
            add(PROP_BANK, px + dx, pz + dz, atan2f(farm.dir.x, farm.dir.y));
        }
    }
}

// Firewood waits at a path until somebody carries it home.
static void scatter_wood(float px, float pz, float road) {
    const uint32_t h = hash3((int)px, (int)pz, 74);
    if (road < 1.8f || road > 4.8f || hash_float(h) > 0.32f) {
        return;
    }
    bool forest = false;
    for (int i = 0; i < 8 && !forest; i++) {
        const float a = step_angle(i, 8);
        forest = landcover_forest(px + 22.0f * cosf(a), pz + 22.0f * sinf(a)) > 0.45f;
    }
    if (!forest) {
        return;
    }
    // along the path
    const float d = 5.0f;
    const float dx = landcover_info(px + d, pz).road - landcover_info(px - d, pz).road;
    const float dz = landcover_info(px, pz + d).road - landcover_info(px, pz - d).road;
    const float yaw = atan2f(dx, dz) + 0.3f * (hash_float(hash_u32(h + 1)) - 0.5f);
    add(hash_float(hash_u32(h + 2)) < 0.5f ? PROP_WOOD : PROP_BRUSHWOOD, px, pz, yaw);
}

void scatter_init(void) {
    const uint8_t* control = landcover_maps()->control;
    for (int z = 0; z < LANDMAP_SIZE; z++) {
        for (int x = 0; x < LANDMAP_SIZE; x++) {
            // landcover_info() would be slow for each pixel
            const uint8_t* c = &control[(z * LANDMAP_SIZE + x) * 4];
            const land_type_t type = (land_type_t)(c[1] & 15);
            const float px = ((float)x + 0.5f) * LANDMAP_CELL - WORLD_HALF;
            const float pz = ((float)z + 0.5f) * LANDMAP_CELL - WORLD_HALF;
            if (type >= LAND_RYE && type <= LAND_FALLOW) {
                scatter_on_field(type, px, pz);
                scatter_bank(px, pz);
            } else if (type == LAND_PASTURE || type == LAND_WILD || type == LAND_CLEARED) {
                scatter_bank(px, pz);
                scatter_wood(px, pz, mix(ROAD_DIST_MIN, ROAD_DIST_MAX, (float)c[2] / 255.0f));
            } else if (type == LAND_SPOIL && hash_float(hash2(x, z)) < 0.55f) {
                const uint32_t h = hash_u32(hash2(x, z));
                const vec2_t p = vec2(px + 4.0f * hash_float(h) - 2.0f, pz + 4.0f * hash_float(hash_u32(h)) - 2.0f);
                const ground_info_t g = ground_info(p.x, p.y);
                if (g.spoil_type != SPOIL_COAL && g.pad > 1.5f) {
                    add(PROP_RUBBLE, p.x, p.y, 6.28f * hash_float(hash_u32(h + 2)));
                }
            } else if (type == LAND_MEADOW) {
                scatter_hay(x, z, px, pz);
            }
        }
    }
    // only now, because add() compares the types
    for (int i = 0; i < state.num; i++) {
        scatter_t* s = &state.items[i];
        if (s->type == PROP_RUBBLE && ground_info(s->x, s->z).spoil_type == SPOIL_RED) {
            s->type = PROP_RED_RUBBLE;
        }
    }
}

int scatter_num(void) {
    return state.num;
}

const scatter_t* scatter_get(int index) {
    return &state.items[index];
}
