// LLM maintained
// Cabbage was the most important one. Potatoes, tomatoes, maize and runner beans only came from America later.
#include "buildings/garden_mesh.h"
#include "base/noise.h"

#define BED_WIDTH (1.15f)
#define PATH_WIDTH (0.42f)
#define FENCE_DIST (0.55f)          // between the fence and the beds
#define BED_HEIGHT (0.16f)

typedef enum { CROP_CABBAGE, CROP_ONION, CROP_CARROT, CROP_BEAN, CROP_HEMP, CROP_NONE, NUM_CROPS } crop_t;

// Both sides are visible. 'lift' is the height of the tip.
static void leaf(vec3_t from, float angle, float len, float lift, float width, uint32_t tint) {
    const vec3_t dir = vec3(cosf(angle), 0.0f, sinf(angle));
    const vec3_t side = vec3(-0.5f * width * dir.z, 0, 0.5f * width * dir.x);
    const vec3_t mid = vm_add(from, vec3(0.55f * len * dir.x, 0.75f * lift, 0.55f * len * dir.z));
    const vec3_t tip = vm_add(from, vec3(len * dir.x, lift, len * dir.z));
    use(MATERIAL_PLASTER, tint);
    const vec3_t a = vm_sub(mid, side), b = vm_add(mid, side);
    mesh_quad(ctx.m, from, b, tip, a);
    mesh_quad(ctx.m, from, a, tip, b);
}

// round, and curved upwards at the edge like a spoon
static void round_leaf(vec3_t p, float angle, float len, float lift, uint32_t tint) {
    // position along the leaf, half of the width, height
    static const vec3_t rows[4] = {
        { .x = 0.15f, .y = 0.10f, .z = 0.05f }, { .x = 0.50f, .y = 0.40f, .z = 0.35f },
        { .x = 0.85f, .y = 0.40f, .z = 0.80f }, { .x = 1.00f, .y = 0.18f, .z = 1.00f },
    };
    const float c = cosf(angle), s = sinf(angle);
    vec3_t v[4][3];
    for (int i = 0; i < 4; i++) {
        for (int k = 0; k < 3; k++) {
            const float u = rows[i].x * len, w = rows[i].y * len * (float)(k - 1);
            const float y = lift * rows[i].z + (k == 1 ? 0.0f : 0.16f * len * rows[i].x);
            v[i][k] = vec3(p.x + u * c - w * s, p.y + y, p.z + u * s + w * c);
        }
    }
    for (int i = 0; i < 6; i++) {
        const int r = i / 2, k = i & 1;
        const vec3_t a = v[r][k], b = v[r][k + 1], d = v[r + 1][k + 1], e = v[r + 1][k];
        use(MATERIAL_PLASTER, tint);
        mesh_quad(ctx.m, a, e, d, b);
        mesh_quad(ctx.m, a, b, d, e);
    }
}

static void cabbage(vec3_t p) {
    static const uint32_t greens[3] = { 0x1C2A18, 0x1E2C22, 0x263018 };
    const uint32_t green = shade(greens[(int)rnd(0.0f, 2.99f)], 0.2f);
    const float size = rnd(0.75f, 1.15f), turn = rnd(0.0f, 6.0f);
    for (int i = 0; i < 9; i++) {
        // the inner ones stand up
        const bool inner = i >= 5;
        const float a = turn + 2.4f * (float)i;
        round_leaf(p, a, (inner ? 0.19f : 0.28f) * size, (inner ? 0.21f : 0.10f) * size, shade(green, 0.15f));
    }
    use(MATERIAL_PLASTER, shade(0x36442A, 0.1f));
    const float r = 0.115f * size;
    mesh_tube(ctx.m, vec3(p.x, p.y + 0.02f, p.z), vec3(p.x, p.y + 0.9f * r, p.z), 0.8f * r, r, 7, false);
    mesh_tube(ctx.m, vec3(p.x, p.y + 0.9f * r, p.z), vec3(p.x, p.y + 1.6f * r, p.z), r, 0.72f * r, 7, false);
    mesh_tube(ctx.m, vec3(p.x, p.y + 1.6f * r, p.z), vec3(p.x, p.y + 1.9f * r, p.z), 0.72f * r, 0.25f * r, 7, true);
}

// thin leaves in a tuft: onions are stiff, the ones of carrots hang down
static void tuft(vec3_t p, int num, float height, float spread, float width, uint32_t tint) {
    const float turn = rnd(0.0f, 6.0f);
    for (int i = 0; i < num; i++) {
        const float h = height * rnd(0.7f, 1.1f);
        leaf(p, turn + 2.4f * (float)i, spread * rnd(0.5f, 1.2f), h, width, shade(tint, 0.25f));
    }
}

// a stem with leaves all around it
static void stalk(vec3_t p, float height, int num, float len, float width, uint32_t tint) {
    use(MATERIAL_PLASTER, 0x222A14);
    const vec3_t top = vec3(p.x + rnd(-0.05f, 0.05f), p.y + height, p.z + rnd(-0.05f, 0.05f));
    mesh_tube(ctx.m, p, top, 0.012f, 0.006f, 3, false);
    for (int i = 0; i < num; i++) {
        const float t = 0.12f + 0.88f * step01(i, num), l = len * (1.15f - 0.65f * t);
        leaf(vm_lerp(p, top, t), 2.4f * (float)i, l, 0.25f * l, width * (1.1f - 0.5f * t), shade(tint, 0.2f));
    }
}

static void plant(crop_t crop, vec3_t p) {
    switch (crop) {
        case CROP_CABBAGE: cabbage(p); break;
        case CROP_ONION: tuft(p, 6, 0.38f, 0.10f, 0.022f, 0x243418); break;
        case CROP_CARROT: tuft(p, 9, 0.22f, 0.17f, 0.035f, 0x203412); break;
        case CROP_BEAN: stalk(p, rnd(0.75f, 1.0f), 9, 0.20f, 0.10f, 0x243018); break;
        case CROP_HEMP: stalk(p, rnd(1.5f, 2.0f), 13, 0.26f, 0.07f, 0x1C2C12); break;
        default: break;
    }
}

// loose earth with sloped sides
static void bed(float hw, float z) {
    const float hd = 0.5f * BED_WIDTH, y = BED_HEIGHT, in = 0.14f, x1 = hw - in, z0 = z - hd, z1 = z + hd;
    use(MATERIAL_SOIL, shade(0x6A5C50, 0.12f));
    mesh_t* m = ctx.m;
    mesh_quad(m, vec3(-hw, -0.1f, z1), vec3(hw, -0.1f, z1), vec3(x1, y, z1 - in), vec3(-x1, y, z1 - in));
    mesh_quad(m, vec3(hw, -0.1f, z0), vec3(-hw, -0.1f, z0), vec3(-x1, y, z0 + in), vec3(x1, y, z0 + in));
    mesh_quad(m, vec3(hw, -0.1f, z1), vec3(hw, -0.1f, z0), vec3(x1, y, z0 + in), vec3(x1, y, z1 - in));
    mesh_quad(m, vec3(-hw, -0.1f, z0), vec3(-hw, -0.1f, z1), vec3(-x1, y, z1 - in), vec3(-x1, y, z0 + in));
    mesh_quad(m, vec3(-x1, y, z1 - in), vec3(x1, y, z1 - in), vec3(x1, y, z0 + in), vec3(-x1, y, z0 + in));
}

void garden_mesh(void) {
    static const struct { float dist; int rows; } spacing[NUM_CROPS] = {
        [CROP_CABBAGE] = { 0.52f, 2 }, [CROP_ONION] = { 0.20f, 3 }, [CROP_CARROT] = { 0.22f, 3 },
        [CROP_BEAN] = { 0.30f, 2 }, [CROP_HEMP] = { 0.26f, 3 }, [CROP_NONE] = { 1.0f, 0 },
    };
    // cabbage in every garden, and something tall only at the back, where it doesn't take the light away
    static const crop_t crops[6] = {
        CROP_ONION, CROP_CARROT, CROP_CABBAGE, CROP_BEAN, CROP_CARROT, CROP_NONE,
    };
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, inner = b->d - 2.0f * FENCE_DIST + PATH_WIDTH;
    const int num = clampi((int)(inner / (BED_WIDTH + PATH_WIDTH)), 1, 8);
    const float step = inner / (float)num, len = hw - FENCE_DIST;
    for (int i = 0; i < num; i++) {
        const float z = -hd + FENCE_DIST + 0.5f * BED_WIDTH + step * (float)i;
        bed(len, z);
        crop_t crop = i == 1 || num == 1 ? CROP_CABBAGE : crops[(int)rnd(0.0f, 5.99f)];
        crop = i == 0 && num > 2 ? (chance(0.5f) ? CROP_HEMP : CROP_BEAN) : crop;
        const int rows = spacing[crop].rows;
        for (int k = 0; k < rows; k++) {
            const float dz = 0.74f * BED_WIDTH * (((float)k + 0.5f) / (float)rows - 0.5f), dist = spacing[crop].dist;
            for (float x = -len + 0.32f + ((k & 1) ? 0.5f * dist : 0.0f); x < len - 0.25f; x += dist) {
                // some are already in the pot
                if (!chance(0.08f)) {
                    plant(crop, vec3(x + rnd(-0.04f, 0.04f), BED_HEIGHT - 0.01f, z + dz + rnd(-0.04f, 0.04f)));
                }
            }
        }
    }
    // the gate is in the front
    const float gate = 0.5f, x = rnd(-0.3f, 0.3f) * b->w;
    wattle(vec2(-hw, -hd), vec2(hw, -hd), b->h);
    wattle(vec2(-hw, hd), vec2(-hw, -hd), b->h);
    wattle(vec2(hw, -hd), vec2(hw, hd), b->h);
    wattle(vec2(-hw, hd), vec2(x - gate, hd), b->h);
    wattle(vec2(x + gate, hd), vec2(hw, hd), b->h);
    use(MATERIAL_PLANKS, old_wood());
    for (int i = 0; i < 4; i++) {
        const float px = x - gate + 0.12f + 0.25f * (float)i, y = ground_at(px, hd);
        mesh_beam(ctx.m, vec3(px, y + 0.08f, hd), vec3(px, y + 0.95f * b->h, hd), 0.17f, 0.03f);
    }
    const float y = ground_at(x, hd);
    mesh_beam(ctx.m, vec3(x - gate, y + 0.25f * b->h, hd + 0.03f), vec3(x + gate, y + 0.75f * b->h, hd + 0.03f), 0.05f,
        0.08f);
}
