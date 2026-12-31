// LLM maintained
#include "procgen/prop.h"
#include "procgen/materials.h"
#include "procgen/impl/detail_list.h"
#include "base/noise.h"
#include "base/rng.h"

#define CLEAN (0.098f)          // as 'variation': a part of the thatch without moss

static void use(mesh_t* m, int material, uint32_t tint) {
    m->material = (uint8_t)material;
    m->tint = tint;
}

static void add(mesh_t* m, detail_list_t* details, detail_type_t type, vec3_t pos, float yaw, vec3_t scale,
                uint32_t tint, float variation) {
    const vec3_t x = vec3(cosf(yaw), 0, -sinf(yaw)), y = vec3(0, 1, 0), z = vec3(-x.z, 0, x.x);
    detail_list_add(details, m, type, frame44(x, y, z, pos), scale, tint, variation);
}

static void shock(mesh_t* m, detail_list_t* details, rng_t* rng) {
    static const uint32_t tints[4] = { 0x808080, 0x79756F, 0x75787A, 0x868278 };
    const float h = rng_range(rng, 0.92f, 1.08f), w = rng_range(rng, 0.93f, 1.07f), yaw = rng_range(rng, 0.0f, 6.28f);
    const uint32_t tint = tints[rng_int(rng, 4)];
    add(m, details, DETAIL_SHOCK, vec3(0, 0, 0), yaw, vec3(w, h, w), tint, CLEAN);
}

static void haycock(mesh_t* m, detail_list_t* details, rng_t* rng) {
    const float r = rng_range(rng, 0.75f, 1.15f), h = r * rng_range(rng, 1.15f, 1.4f);
    const float yaw = rng_range(rng, 0.0f, 6.28f);
    const uint32_t tint = rng_float(rng) < 0.5f ? 0x808080 : 0x8D848F;
    add(m, details, DETAIL_HAYCOCK, vec3(0, 0, 0), yaw, vec3(r, h, r), tint, CLEAN);
}

static void dung(mesh_t* m, detail_list_t* details, rng_t* rng) {
    const float r = rng_range(rng, 0.38f, 0.60f), h = rng_range(rng, 0.25f, 0.4f), yaw = rng_range(rng, 0.0f, 6.28f);
    add(m, details, DETAIL_DUNG, vec3(0, 0, 0), yaw, vec3(r, h, r), 0x808080, rng_float(rng));
}

// 'r' is its radius, and 'pos' the lowest point. 'first' is the first type of the stones.
static void stone(mesh_t* m, detail_list_t* details, rng_t* rng, detail_type_t first, vec3_t pos, float r,
                  uint32_t tint) {
    const detail_type_t type = first + rng_int(rng, DETAIL_NUM_FIELD_STONES);
    const vec3_t scale = vec3(2.0f * r, 1.2f * r, 2.0f * r * rng_range(rng, 0.7f, 1.0f));
    const float yaw = rng_range(rng, 0.0f, 6.28f);
    add(m, details, type, vec3(pos.x, pos.y + 0.6f * r, pos.z), yaw, scale, tint, rng_float(rng));
}

// Replaces all stones of a bank or a heap in the distance. It's along z, and follows the slope of the ground. It has to
// be added before the stones, so that the random numbers are the same with and without them.
static void far_stones(mesh_t* m, detail_list_t* details, rng_t* rng, const mesh_ground_t* ground, detail_type_t type,
                       float stretch, uint32_t tint) {
    // turned around, it looks different
    const float turn = rng_float(rng) < 0.5f ? 1.0f : -1.0f, r = 1.5f * stretch;
    const float y0 = ground->height(0.0f, -r, ground->arg), y1 = ground->height(0.0f, r, ground->arg);
    const mat44_t frame = frame44(vec3(0, 0, turn), vec3(0, 1, 0), vec3(-turn, 0, 0), vec3(0, 0.5f * (y0 + y1), 0));
    detail_t* res = detail_list_add(details, m, type, frame, vec3(stretch, 1, 1), tint, rng_float(rng));
    res->slope = turn * (y1 - y0) / (2.0f * r);
}

// a heap, the long side is along z
static void stones(mesh_t* m, detail_list_t* details, rng_t* rng, const mesh_ground_t* ground, bool simple) {
    const int num = simple ? 0 : 16;
    const float len = rng_range(rng, 0.9f, 2.4f);
    rng_t far_rng = *rng;
    far_stones(m, details, &far_rng, ground, DETAIL_HEAP, (2.0f * len + 0.6f) / DETAIL_HEAP_LENGTH, 0x5E5C56);
    for (int i = 0; i < num; i++) {
        // the first ones lie on the ground, the others on top of them in the middle
        const bool top = 3 * i >= 2 * num;
        const float t = rng_range(rng, -1.0f, 1.0f) * (top ? 0.6f : 1.0f);
        const float side = rng_range(rng, -0.6f, 0.6f) * (top ? 0.5f : 1.0f);
        const float r = 0.34f * rng_range(rng, 0.7f, 1.3f);
        // it can be on a slope
        const float y = ground->height(side, t * len, ground->arg) + (top ? 0.36f * (1.0f - t * t) : 0.0f);
        const uint32_t grey = (uint32_t)rng_int(rng, 36) * 0x010101;
        stone(m, details, rng, DETAIL_FIELD_STONE, vec3(side, y - 0.5f * r, t * len), r, 0x4C4A44 + grey);
    }
}

// A part of a long bank, the ground below is already higher. Its neighbours overlap a bit, so no gap is visible.
static void bank(mesh_t* m, detail_list_t* details, rng_t* rng, const mesh_ground_t* ground, bool simple) {
    rng_t far_rng = *rng;
    const detail_type_t type = DETAIL_BANK + rng_int(&far_rng, DETAIL_NUM_BANKS);
    const uint32_t far_grey = (uint32_t)rng_int(&far_rng, 28) * 0x010101;
    far_stones(m, details, &far_rng, ground, type, 1.0f, 0x8A877D + far_grey);
    for (int i = 0; i < (simple ? 0 : 34); i++) {
        // most stones are in the middle, large ones were rolled there first and stick out of the smaller ones
        const float side = 0.62f * (rng_range(rng, -1.0f, 1.0f) + rng_range(rng, -1.0f, 1.0f));
        const float z = rng_range(rng, -0.5f, 0.5f) * PROP_BANK_LENGTH * 1.15f, t = rng_float(rng);
        const float r = 0.15f + 0.28f * t * t;
        const float y = ground->height(side, z, ground->arg) - rng_range(rng, 0.25f, 0.65f) * r;
        const uint32_t grey = (uint32_t)rng_int(rng, 44) * 0x010101;
        stone(m, details, rng, DETAIL_FIELD_STONE, vec3(side, y, z), r, 0x8A877D + grey);
    }
}

static void rubble(mesh_t* m, detail_list_t* details, rng_t* rng, const mesh_ground_t* ground, bool red, bool simple) {
    for (int i = 0; i < 11; i++) {
        const float x = rng_range(rng, -2.4f, 2.4f), z = rng_range(rng, -2.4f, 2.4f), t = rng_float(rng);
        const float r = 0.07f + 0.30f * t * t * t;
        // the ground is steep
        const float y = ground->height(x, z, ground->arg) - 0.45f * r;
        const uint32_t grey = (uint32_t)rng_int(rng, 30) * 0x010101;
        const uint32_t tint = (red && rng_float(rng) < 0.6f ? 0xD85A44 : 0xC0B8AE) + grey;
        const int num = details->num;
        stone(m, details, rng, DETAIL_RUBBLE, vec3(x, y, z), r, tint);
        // removed again, so that the others are at the same place in both lists
        if (simple && r < 0.17f) {
            details->num = num;
        }
    }
}

// Two stakes on each side hold the logs. They are one meter long, and across the stack.
static void wood(mesh_t* m, detail_list_t* details, rng_t* rng, const mesh_ground_t* ground, bool simple) {
    const float hw = rng_range(rng, 0.9f, 1.5f), h = rng_range(rng, 0.7f, 1.15f), size = 0.17f;
    // it lies along the slope
    const float slope = (ground->height(1.0f, 0.0f, ground->arg) - ground->height(-1.0f, 0.0f, ground->arg)) * 0.5f;
    const vec3_t along = vm_normalize(vec3(1.0f, slope, 0.0f)), up = vec3(-along.y, along.x, 0.0f);
    const mat44_t stack = frame44(along, up, vec3(0, 0, 1), vec3(0.0f, 0.5f * h + 0.02f, 0.0f));
    detail_list_add(details, m, DETAIL_STACK, stack, vec3(2.0f * hw + size, h, 1), 0x808080, 0.0f);
    if (simple) {
        return;
    }
    for (int row = 0; (float)row * 0.86f * size < h; row++) {
        const float y = 0.10f + (float)row * 0.86f * size, shift = (row & 1) ? 0.5f * size : 0.0f;
        for (float x = -hw + shift; x <= hw; x += size) {
            const float r = 0.5f * size * rng_range(rng, 0.82f, 1.08f), z = rng_range(rng, -0.06f, 0.06f);
            const float px = x + rng_range(rng, -0.01f, 0.01f), py = y + slope * x;
            const uint32_t grey = (uint32_t)rng_int(rng, 32) * 0x010101;
            const detail_type_t type = rng_float(rng) < 0.12f ? DETAIL_BIRCH_LOG : DETAIL_LOG;
            const mat44_t frame = frame44(vec3(1, 0, 0), vec3(0, 0, 1), vec3(0, -1, 0), vec3(px, py, z));
            detail_list_add(details, m, type, frame, vec3(2.0f * r, 1, 2.0f * r), 0x727272 + grey, rng_float(rng));
        }
    }
    use(m, MATERIAL_SPRUCE, 0x6A6458);
    for (int i = 0; i < 4; i++) {
        const float side = (i & 1) ? 1.0f : -1.0f, x = side * (hw + 0.13f), z = (i & 2) ? 0.3f : -0.3f;
        const float y = ground->height(x, z, ground->arg);
        mesh_tube(m, vec3(x, y - 0.3f, z), vec3(x + 0.08f * side, y + h + 0.25f, z), 0.045f, 0.035f, 5, true);
    }
}

// Branches and twigs were too good to leave them in the forest.
static void brushwood(mesh_t* m, detail_list_t* details, rng_t* rng, const mesh_ground_t* ground) {
    const float r = 0.19f, len = 0.75f;
    // it lies along the slope
    const float slope = (ground->height(len, 0.0f, ground->arg) - ground->height(-len, 0.0f, ground->arg)) * 0.5f / len;
    const vec3_t along = vm_normalize(vec3(1.0f, slope, 0.0f)), up = vec3(-along.y, along.x, 0.0f);
    const int rows = 2 + rng_int(rng, 2);
    for (int row = 0; row < rows; row++) {
        const int num = rows + 1 - row;
        for (int i = 0; i < num; i++) {
            const float z = ((float)i - 0.5f * (float)(num - 1)) * 2.0f * r, above = r * (0.8f + 1.7f * (float)row);
            const float turn = rng_float(rng) < 0.5f ? 1.0f : -1.0f, x = rng_range(rng, -0.12f, 0.12f);
            const float y = ground->height(0.0f, z, ground->arg) + slope * x + above;
            const uint32_t grey = (uint32_t)rng_int(rng, 24) * 0x010101;
            // turned around its own axis, so that they don't look the same
            const float a = rng_range(rng, 0.0f, 6.28f);
            const float c = cosf(a), s = sinf(a);
            const mat44_t frame = frame44(vm_mul(along, turn), vec3(up.x * c, up.y * c, s),
                vm_mul(vec3(-up.x * s, -up.y * s, c), turn), vec3(x, y, z));
            detail_list_add(details, m, DETAIL_BUNDLE, frame, vec3(1, 1, 1), 0x747474 + grey, rng_float(rng));
        }
    }
}

void prop_mesh(mesh_t* m, detail_list_t* details, prop_type_t type, uint32_t seed, mesh_ground_t ground, bool simple) {
    rng_t rng = rng_init(hash_u32(seed + 7));
    switch (type) {
        case PROP_SHOCK: shock(m, details, &rng); break;
        case PROP_HAYCOCK: haycock(m, details, &rng); break;
        case PROP_STONES: stones(m, details, &rng, &ground, simple); break;
        case PROP_BANK: bank(m, details, &rng, &ground, simple); break;
        case PROP_DUNG: dung(m, details, &rng); break;
        case PROP_RUBBLE: case PROP_RED_RUBBLE:
            rubble(m, details, &rng, &ground, type == PROP_RED_RUBBLE, simple);
            break;
        case PROP_WOOD: wood(m, details, &rng, &ground, simple); break;
        case PROP_BRUSHWOOD: brushwood(m, details, &rng, &ground); break;
        case NUM_PROP_TYPES: break;
    }
}
