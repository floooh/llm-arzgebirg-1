// LLM maintained
#include "procgen/prop.h"
#include "procgen/materials.h"
#include "base/noise.h"
#include "base/rng.h"

static void use(mesh_t* m, int material, uint32_t tint) {
    m->material = (uint8_t)material;
    m->tint = tint;
}

static vec3_t around(float angle, float radius, float y) {
    return vec3(radius * cosf(angle), y, radius * sinf(angle));
}

// a bundle of stalks, the band in the middle is the narrowest part
static void sheaf(mesh_t* m, vec3_t foot, vec3_t top) {
    const vec3_t band = vm_lerp(foot, top, 0.6f);
    mesh_tube(m, foot, band, 0.17f, 0.10f, 6, false);
    mesh_tube(m, band, top, 0.10f, 0.20f, 6, true);
}

// sheaves lean against each other, with another one as a roof on top
static void shock(mesh_t* m, rng_t* rng, bool detail) {
    const float h = rng_range(rng, 1.15f, 1.35f);
    static const uint32_t tints[4] = { 0xB8A67C, 0xAE986C, 0xA89C76, 0xC0A874 };
    use(m, MATERIAL_THATCH, tints[rng_int(rng, 4)]);
    if (!detail) {
        m->material = MATERIAL_STRAW;
        mesh_tube(m, vec3(0, -0.2f, 0), vec3(0, 0.75f * h, 0), 0.72f, 0.34f, 7, false);
        mesh_tube(m, vec3(0, 0.70f * h, 0), vec3(0, h + 0.2f, 0), 0.55f, 0.10f, 7, true);
        return;
    }
    const float turn = rng_range(rng, 0.0f, 1.0f);
    for (int i = 0; i < 8; i++) {
        const float a = turn + step_angle(i, 8) + rng_range(rng, -0.12f, 0.12f);
        sheaf(m, around(a, 0.52f, -0.1f), around(a, 0.14f, h * rng_range(rng, 0.9f, 1.0f)));
    }
    // the ears hang down
    mesh_tube(m, vec3(0, h - 0.28f, 0), vec3(0, h + 0.05f, 0), 0.50f, 0.17f, 10, false);
    mesh_tube(m, vec3(0, h + 0.05f, 0), vec3(0, h + 0.34f, 0), 0.10f, 0.17f, 8, true);
}

static void haycock(mesh_t* m, rng_t* rng, bool detail) {
    const float r = rng_range(rng, 0.75f, 1.15f), h = r * rng_range(rng, 1.15f, 1.4f);
    const int segs = detail ? 14 : 7;
    use(m, MATERIAL_THATCH, rng_float(rng) < 0.5f ? 0x8E8E58 : 0x9C9262);
    mesh_tube(m, vec3(0, -0.3f, 0), vec3(0, 0.45f * h, 0), r, 0.86f * r, segs, false);
    mesh_tube(m, vec3(0, 0.45f * h, 0), vec3(0, 0.82f * h, 0), 0.86f * r, 0.5f * r, segs, false);
    mesh_tube(m, vec3(0, 0.82f * h, 0), vec3(0, h, 0), 0.5f * r, 0.05f, segs, false);
}

// a heap, the long side is along z
static void stones(mesh_t* m, rng_t* rng, bool detail) {
    const int num = detail ? 16 : 5;
    const float len = rng_range(rng, 0.9f, 2.4f), size = detail ? 0.34f : 0.6f;
    for (int i = 0; i < num; i++) {
        const float t = rng_range(rng, -1.0f, 1.0f), side = rng_range(rng, -0.6f, 0.6f);
        const float r = size * rng_range(rng, 0.7f, 1.3f);
        const float y = 0.45f * (1.0f - t * t) * (1.0f - fabsf(side)) * rng_range(rng, 0.3f, 1.2f);
        const uint32_t grey = (uint32_t)rng_int(rng, 36);
        use(m, MATERIAL_ROCK, 0x4C4A44 + grey * 0x010101);
        const vec3_t p = vec3(side, y - 0.5f * r, t * len);
        const vec3_t mid = vm_add(p, vec3(rng_range(rng, -0.1f, 0.1f), 0.75f * r, rng_range(rng, -0.1f, 0.1f)));
        mesh_tube(m, p, mid, r, 0.85f * r, 5, false);
        mesh_tube(m, mid, vm_add(mid, vec3(0, 0.4f * r, 0)), 0.85f * r, 0.35f * r, 5, true);
    }
}

static void rubble(mesh_t* m, rng_t* rng, const mesh_ground_t* ground, bool red, bool detail) {
    for (int i = 0; i < (detail ? 11 : 3); i++) {
        const float x = rng_range(rng, -2.4f, 2.4f), z = rng_range(rng, -2.4f, 2.4f), t = rng_float(rng);
        const float r = 0.07f + 0.30f * t * t * t + (detail ? 0.0f : 0.12f);
        // the ground is steep
        const float y = ground->height(x, z, ground->arg) - 0.45f * r;
        const uint32_t grey = (uint32_t)rng_int(rng, 30) * 0x010101;
        use(m, MATERIAL_ROCK, (red && rng_float(rng) < 0.6f ? 0xD85A44 : 0xC0B8AE) + grey);
        const vec3_t p = vec3(x, y, z), mid = vm_add(p, vec3(0.1f * r, 0.9f * r, -0.1f * r));
        mesh_tube(m, p, mid, r, 0.8f * r, 5, false);
        mesh_tube(m, mid, vm_add(mid, vec3(0, 0.35f * r, 0)), 0.8f * r, 0.3f * r, 5, true);
    }
}

static void dung(mesh_t* m, rng_t* rng, bool detail) {
    const float r = rng_range(rng, 0.38f, 0.60f), h = rng_range(rng, 0.25f, 0.4f);
    const int segs = detail ? 10 : 5;
    use(m, MATERIAL_DUNG, 0x746C64);
    mesh_tube(m, vec3(0, -0.15f, 0), vec3(0, 0.55f * h, 0), r, 0.7f * r, segs, false);
    mesh_tube(m, vec3(0, 0.55f * h, 0), vec3(0, h, 0), 0.7f * r, 0.15f * r, segs, true);
}

// Two stakes on each side hold the logs. They are one meter long, and across the stack.
static void wood(mesh_t* m, rng_t* rng, const mesh_ground_t* ground, bool detail) {
    const float hw = rng_range(rng, 0.9f, 1.5f), h = rng_range(rng, 0.7f, 1.15f), size = 0.17f;
    // it lies along the slope
    const float slope = (ground->height(1.0f, 0.0f, ground->arg) - ground->height(-1.0f, 0.0f, ground->arg)) * 0.5f;
    if (!detail) {
        use(m, MATERIAL_LOGS, 0x746654);
        mesh_box(m, vec3(0, 0.5f * h, 0), vec3(2.0f * hw, h + 0.2f, 1.0f));
        return;
    }
    for (int row = 0; (float)row * 0.86f * size < h; row++) {
        const float y = 0.10f + (float)row * 0.86f * size, shift = (row & 1) ? 0.5f * size : 0.0f;
        for (float x = -hw + shift; x <= hw; x += size) {
            const float r = 0.5f * size * rng_range(rng, 0.82f, 1.08f), z = rng_range(rng, -0.06f, 0.06f);
            const float px = x + rng_range(rng, -0.01f, 0.01f), py = y + slope * x;
            const uint32_t grey = (uint32_t)rng_int(rng, 32) * 0x010101;
            use(m, rng_float(rng) < 0.12f ? MATERIAL_BIRCH : MATERIAL_SPRUCE, 0x686056 + grey);
            mesh_tube(m, vec3(px, py, z - 0.5f), vec3(px, py, z + 0.5f), r, r, 6, false);
            use(m, MATERIAL_PLANKS, 0x8A7658 + grey);
            mesh_tube(m, vec3(px, py, z + 0.49f), vec3(px, py, z + 0.5f), r, r, 6, true);
            mesh_tube(m, vec3(px, py, z - 0.49f), vec3(px, py, z - 0.5f), r, r, 6, true);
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
static void brushwood(mesh_t* m, rng_t* rng, bool detail) {
    const float r = 0.19f, len = 0.75f;
    const int rows = 2 + rng_int(rng, 2);
    for (int row = 0; row < rows; row++) {
        const int num = rows + 1 - row;
        for (int i = 0; i < num; i++) {
            const float z = ((float)i - 0.5f * (float)(num - 1)) * 2.0f * r, y = r * (0.8f + 1.7f * (float)row);
            const float turn = rng_float(rng) < 0.5f ? 1.0f : -1.0f, x = rng_range(rng, -0.12f, 0.12f);
            use(m, MATERIAL_THATCH, 0x5C4C3C + (uint32_t)rng_int(rng, 20) * 0x010101);
            const vec3_t foot = vec3(x - turn * len, y, z), band = vec3(x, y, z), top = vec3(x + turn * len, y, z);
            mesh_tube(m, foot, band, 0.95f * r, 0.80f * r, detail ? 8 : 5, false);
            mesh_tube(m, band, top, 0.80f * r, 1.05f * r, detail ? 8 : 5, false);
            use(m, MESH_PLAIN, 0x241C15);
            mesh_tube(m, vm_lerp(band, foot, 0.98f), foot, 0.93f * r, 0.93f * r, detail ? 8 : 5, true);
            mesh_tube(m, vm_lerp(band, top, 0.98f), top, 1.03f * r, 1.03f * r, detail ? 8 : 5, true);
            for (int k = 0; k < (detail ? 30 : 0); k++) {
                const float a = rng_range(rng, 0.0f, 6.28f), d = 0.95f * r * sqrtf(rng_float(rng));
                const bool end = k < 9;
                const float from_x = end ? foot.x + 0.1f * turn : top.x - 0.25f * turn;
                const vec3_t from = vec3(from_x, y + d * sinf(a), z + d * cosf(a));
                const float l = end ? -rng_range(rng, 0.12f, 0.20f) : rng_range(rng, 0.35f, 0.75f);
                const float spread = end ? 1.0f : rng_range(rng, 1.1f, 1.9f);
                const vec3_t to = vec3(from.x + turn * l, y + spread * d * sinf(a), z + spread * d * cosf(a));
                use(m, MATERIAL_SPRUCE, 0x5A5044 + (uint32_t)rng_int(rng, 40) * 0x010101);
                mesh_tube(m, from, to, end ? 0.022f : 0.012f, end ? 0.020f : 0.003f, 3, end);
            }
        }
    }
}

// Straw and hay let some light through. With normals which look more upwards, the side in the shadow isn't black.
static void soften(mesh_t* m, int first) {
    for (int i = first; i < m->num_verts; i++) {
        int8_t* n = m->verts[i].normal;
        const vec3_t soft = vm_normalize(vec3((float)n[0], (float)n[1] + 110.0f, (float)n[2]));
        n[0] = to_s8(soft.x);
        n[1] = to_s8(soft.y);
        n[2] = to_s8(soft.z);
    }
}

void prop_mesh(mesh_t* m, prop_type_t type, uint32_t seed, mesh_ground_t ground, bool detail) {
    rng_t rng = rng_init(hash_u32(seed + 7));
    const int first = m->num_verts;
    switch (type) {
        case PROP_SHOCK: shock(m, &rng, detail); soften(m, first); break;
        case PROP_HAYCOCK: haycock(m, &rng, detail); soften(m, first); break;
        case PROP_STONES: stones(m, &rng, detail); break;
        case PROP_DUNG: dung(m, &rng, detail); break;
        case PROP_RUBBLE: case PROP_RED_RUBBLE: rubble(m, &rng, &ground, type == PROP_RED_RUBBLE, detail); break;
        case PROP_WOOD: wood(m, &rng, &ground, detail); break;
        case PROP_BRUSHWOOD: brushwood(m, &rng, detail); break;
        case NUM_PROP_TYPES: break;
    }
}
