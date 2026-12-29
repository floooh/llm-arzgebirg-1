// LLM maintained
// Cabbage was the most important one. Potatoes, tomatoes, maize and runner beans only came from America later.
#include "procgen/impl/garden_mesh.h"
#include "procgen/impl/building_parts.h"
#include "base/noise.h"

#define BED_WIDTH (1.15f)
#define PATH_WIDTH (0.42f)
#define FENCE_DIST (0.55f)          // between the fence and the beds
#define BED_HEIGHT (0.16f)

typedef enum { CROP_CABBAGE, CROP_ONION, CROP_CARROT, CROP_BEAN, CROP_HEMP, CROP_NONE, NUM_CROPS } crop_t;

// There are thousands of leaves in a garden, so both sides use the same vertices. The normal isn't the real one, it
// points up and away from the plant. This looks right from both sides, because light shines through leaves.
static int leaf_vertex(vec3_t p, vec3_t normal) {
    return mesh_vertex(ctx.m, &(mesh_vertex_t){
        .pos = p, .normal = vm_normalize(normal), .uv = vec2(p.x + p.y, p.z), .ao = 1.0f,
    });
}

static void leaf_triangle(int a, int b, int c) {
    mesh_triangle(ctx.m, a, b, c);
    mesh_triangle(ctx.m, a, c, b);
}

// 'lift' is the height of the tip
static void leaf(vec3_t from, float angle, float len, float lift, float width, uint32_t tint) {
    const vec3_t dir = vec3(cosf(angle), 0.0f, sinf(angle));
    const vec3_t side = vec3(-0.5f * width * dir.z, 0, 0.5f * width * dir.x);
    const vec3_t tip = vm_add(from, vec3(len * dir.x, lift, len * dir.z));
    const vec3_t n = vec3(0.6f * dir.x, 1.0f, 0.6f * dir.z);
    use(MATERIAL_PLASTER, tint);
    if (width < 0.04f) {
        // too thin to see that it's bent
        leaf_triangle(
            leaf_vertex(vm_sub(from, side), n), leaf_vertex(vm_add(from, side), n), leaf_vertex(tip, n)
        );
        return;
    }
    const vec3_t mid = vm_add(from, vec3(0.55f * len * dir.x, 0.75f * lift, 0.55f * len * dir.z));
    const int a = leaf_vertex(from, n), b = leaf_vertex(vm_add(mid, side), n);
    const int c = leaf_vertex(tip, n), d = leaf_vertex(vm_sub(mid, side), n);
    leaf_triangle(a, b, c);
    leaf_triangle(a, c, d);
}

// Round, and curved upwards at the edge like a spoon. The outer ones are seen from above, the inner ones from outside.
static void round_leaf(vec3_t p, float angle, float len, float lift, bool inner, uint32_t tint) {
    // position along the leaf, across, height
    static const vec3_t shape[6] = {
        { .x = 0.10f, .y = 0.00f, .z = 0.05f }, { .x = 0.62f, .y = -0.42f, .z = 0.50f },
        { .x = 0.62f, .y = 0.00f, .z = 0.50f }, { .x = 0.62f, .y = 0.42f, .z = 0.50f },
        { .x = 0.98f, .y = -0.22f, .z = 0.95f }, { .x = 0.98f, .y = 0.22f, .z = 0.95f },
    };
    const float c = cosf(angle), s = sinf(angle), out = inner ? 1.4f : -0.2f, across = inner ? 1.2f : -1.0f;
    use(MATERIAL_PLASTER, tint);
    int v[6];
    for (int i = 0; i < 6; i++) {
        const float u = shape[i].x * len, w = shape[i].y * len;
        const vec3_t n = vec3(out * c - across * shape[i].y * s, 1.0f, out * s + across * shape[i].y * c);
        const float y = lift * shape[i].z + 0.38f * fabsf(w) * shape[i].x;
        v[i] = leaf_vertex(vec3(p.x + u * c - w * s, p.y + y, p.z + u * s + w * c), n);
    }
    leaf_triangle(v[0], v[1], v[2]);
    leaf_triangle(v[0], v[2], v[3]);
    leaf_triangle(v[1], v[4], v[2]);
    leaf_triangle(v[2], v[4], v[5]);
    leaf_triangle(v[2], v[5], v[3]);
}

static void cabbage_head(vec3_t p, float r) {
    enum { SEGS = 6 };
    const int first = ctx.m->num_verts;
    for (int i = 0; i < 2 * SEGS; i++) {
        const float a = 2.0f * VECMATH_PI * (float)(i % SEGS) / SEGS, x = cosf(a), z = sinf(a);
        const bool upper = i >= SEGS;
        const float radius = upper ? 0.80f * r : r, y = upper ? 1.5f * r : 0.5f * r;
        leaf_vertex(vec3(p.x + radius * x, p.y + y, p.z + radius * z), vec3(x, upper ? 0.9f : 0.0f, z));
    }
    const int top = leaf_vertex(vec3(p.x, p.y + 1.95f * r, p.z), vec3(0, 1, 0));
    for (int i = 0; i < SEGS; i++) {
        const int a = first + i, b = first + (i + 1) % SEGS;
        mesh_triangle(ctx.m, a, a + SEGS, b);
        mesh_triangle(ctx.m, b, a + SEGS, b + SEGS);
        mesh_triangle(ctx.m, a + SEGS, top, b + SEGS);
    }
}

static void cabbage(vec3_t p) {
    static const uint32_t greens[3] = { 0x1C2A18, 0x1E2C22, 0x263018 };
    const uint32_t green = shade(greens[(int)rnd(0.0f, 2.99f)], 0.2f);
    const float size = rnd(0.75f, 1.15f), turn = rnd(0.0f, 6.0f);
    for (int i = 0; i < 9; i++) {
        // the inner ones stand up
        const bool inner = i >= 5;
        const float a = turn + 2.4f * (float)i, len = (inner ? 0.19f : 0.28f) * size;
        round_leaf(p, a, len, (inner ? 0.21f : 0.10f) * size, inner, shade(green, 0.15f));
    }
    use(MATERIAL_PLASTER, shade(0x36442A, 0.1f));
    cabbage_head(p, 0.115f * size);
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
    int base[3];
    for (int i = 0; i < 3; i++) {
        const float a = 2.0f * VECMATH_PI * (float)i / 3.0f, x = cosf(a), z = sinf(a);
        base[i] = leaf_vertex(vec3(p.x + 0.014f * x, p.y, p.z + 0.014f * z), vec3(x, 0.3f, z));
    }
    const int end = leaf_vertex(top, vec3(0, 1, 0));
    for (int i = 0; i < 3; i++) {
        mesh_triangle(ctx.m, base[i], end, base[(i + 1) % 3]);
    }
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

// Loose earth with sloped sides. 'l' and 'r' are the heights of the ground at the ends.
static void bed(float hw, float z, float l, float r) {
    const float hd = 0.5f * BED_WIDTH, y = BED_HEIGHT, in = 0.14f, x1 = hw - in, z0 = z - hd, z1 = z + hd;
    use(MATERIAL_SOIL, shade(0x6A5C50, 0.12f));
    mesh_t* m = ctx.m;
    const vec3_t a = vec3(-hw, l - 0.2f, z1), b = vec3(hw, r - 0.2f, z1), c = vec3(hw, r - 0.2f, z0);
    const vec3_t d = vec3(-hw, l - 0.2f, z0);
    const vec3_t ta = vec3(-x1, l + y, z1 - in), tb = vec3(x1, r + y, z1 - in), tc = vec3(x1, r + y, z0 + in);
    const vec3_t td = vec3(-x1, l + y, z0 + in);
    mesh_quad(m, a, b, tb, ta);
    mesh_quad(m, c, d, td, tc);
    mesh_quad(m, b, c, tc, tb);
    mesh_quad(m, d, a, ta, td);
    mesh_quad(m, ta, tb, tc, td);
}

//=== herbs ====================================================================
static void flower(vec3_t p, float radius, uint32_t tint) {
    use(MATERIAL_PLASTER, shade(tint, 0.15f));
    const int center = leaf_vertex(vec3(p.x, p.y + 0.5f * radius, p.z), vec3(0, 1, 0));
    for (int i = 0; i < 5; i++) {
        const float a = 2.0f * VECMATH_PI * (float)i / 5.0f, x = cosf(a), z = sinf(a);
        leaf_vertex(vec3(p.x + radius * x, p.y + 0.2f * radius, p.z + radius * z), vec3(0.6f * x, 1.0f, 0.6f * z));
    }
    for (int i = 0; i < 5; i++) {
        leaf_triangle(center, center + 1 + i, center + 1 + (i + 1) % 5);
    }
}

typedef struct {
    float height, spread, width;    // of the leaves
    int leaves;
    bool tall;                      // one stem with leaves instead of a low bush
    float dist;                     // between two plants
    uint32_t tint, flower;          // flower 0: it doesn't bloom in late summer
    float bloom;                    // size of the flowers
} herb_t;

// Only plants which are in old lists for monastery gardens, see "Gardens of the monastery" in docs/spec/places.md.
static const herb_t herbs[] = {
    { 0.34f, 0.24f, 0.060f, 20, false, 0.42f, 0x2C3229, 0, 0 },                 // sage
    { 0.40f, 0.20f, 0.045f, 20, false, 0.40f, 0x1F2B28, 0x3E3810, 0.035f },     // rue
    { 1.45f, 0.30f, 0.020f, 16, true, 0.52f, 0x1E2911, 0x40380C, 0.12f },       // fennel
    { 1.30f, 0.34f, 0.150f, 12, true, 0.60f, 0x15220E, 0, 0 },                  // lovage
    { 0.38f, 0.16f, 0.055f, 18, false, 0.30f, 0x172514, 0x2F2534, 0.040f },     // mint
    { 0.62f, 0.16f, 0.050f, 7, false, 0.26f, 0x1F2C1C, 0, 0 },                  // iris
    { 0.75f, 0.20f, 0.090f, 9, true, 0.34f, 0x222C1F, 0x2E2B1C, 0.045f },       // poppy, only the capsules are left
    { 0.95f, 0.22f, 0.070f, 13, true, 0.36f, 0x192511, 0x493A04, 0.090f },      // tansy
    { 0.48f, 0.13f, 0.022f, 18, false, 0.32f, 0x1C2815, 0x1A1C45, 0.040f },     // hyssop
    { 0.85f, 0.22f, 0.110f, 11, true, 0.42f, 0x192614, 0x45263A, 0.060f },      // mallow
    { 0.55f, 0.15f, 0.030f, 16, false, 0.34f, 0x242C1E, 0x474641, 0.075f },     // yarrow
    { 0.30f, 0.17f, 0.060f, 13, false, 0.32f, 0x1E2B11, 0x4D2D06, 0.055f },     // marigold
    { 1.10f, 0.18f, 0.040f, 14, true, 0.32f, 0x1B2815, 0, 0 },                  // lily, it blooms earlier
};

static void herb(const herb_t* h, vec3_t p) {
    const float height = h->height * rnd(0.8f, 1.1f);
    if (h->tall) {
        stalk(p, height, h->leaves, h->spread, h->width, h->tint);
    } else {
        tuft(p, h->leaves, height, h->spread, h->width, h->tint);
    }
    if (h->flower) {
        const int num = h->tall ? 3 : (int)rnd(1.0f, 4.99f);
        for (int i = 0; i < num; i++) {
            const float a = 2.4f * (float)i, r = (h->tall ? 0.6f * h->bloom : 0.6f * h->spread) * rnd(0.5f, 1.3f);
            const float y = p.y + height * (h->tall ? rnd(0.94f, 1.02f) : rnd(0.75f, 1.0f));
            flower(vec3(p.x + r * cosf(a), y, p.z + r * sinf(a)), h->bloom, h->flower);
        }
    }
}

// raised, with boards around it
static void herb_bed(float x, float z, float hw, float hd, const herb_t* h) {
    const float y = 0.27f, t = 0.045f;
    use(MATERIAL_PLANKS, old_wood());
    for (int k = -1; k <= 1; k += 2) {
        mesh_beam(ctx.m, vec3(x - hw, 0.12f, z + (float)k * hd), vec3(x + hw, 0.12f, z + (float)k * hd), t, 0.38f);
        mesh_beam(ctx.m, vec3(x + (float)k * hw, 0.12f, z - hd), vec3(x + (float)k * hw, 0.12f, z + hd), t, 0.38f);
        for (int i = -1; i <= 1; i += 2) {
            block(x + (float)k * hw, -0.2f, z + (float)i * hd, 0.09f, 0.58f, 0.09f);
        }
    }
    use(MATERIAL_SOIL, shade(0x5E5248, 0.1f));
    mesh_quad(ctx.m, vec3(x - hw, y, z + hd), vec3(x + hw, y, z + hd), vec3(x + hw, y, z - hd),
        vec3(x - hw, y, z - hd));
    const int nx = (int)((2.0f * hw - 0.25f) / h->dist) + 1, nz = (int)((2.0f * hd - 0.25f) / h->dist) + 1;
    for (int i = 0; i < nx * nz; i++) {
        const float px = x + ((float)(i % nx) - 0.5f * (float)(nx - 1)) * h->dist + rnd(-0.05f, 0.05f);
        const float pz = z + ((float)(i / nx) - 0.5f * (float)(nz - 1)) * h->dist + rnd(-0.05f, 0.05f);
        if (!chance(0.06f)) {
            herb(h, vec3(px, y - 0.01f, pz));
        }
    }
}

// 16 beds like on the plan of St. Gallen, with a wider path in the middle
static void herb_garden(void) {
    enum { NUM = 4 };
    const building_t* b = ctx.b;
    const float path = 0.75f, middle = 0.55f, border = 1.0f;
    const float bw = (b->w - 2.0f * border - middle - path * (NUM - 1)) / NUM;
    const float bd = (b->d - 2.0f * border - middle - path * (NUM - 1)) / NUM;
    const int first = (int)(b->seed % COUNTOF(herbs));
    for (int i = 0; i < NUM * NUM; i++) {
        const int ix = i % NUM, iz = i / NUM;
        const float x = -0.5f * b->w + border + ((float)ix + 0.5f) * bw + (float)ix * path + (ix > 1 ? middle : 0.0f);
        const float z = -0.5f * b->d + border + ((float)iz + 0.5f) * bd + (float)iz * path + (iz > 1 ? middle : 0.0f);
        herb_bed(x, z, 0.5f * bw, 0.5f * bd, &herbs[(first + 5 * i) % COUNTOF(herbs)]);
    }
}

//=== vegetables ===============================================================
static void vegetables(void) {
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
        const float left = ground_at(-len, z), right = ground_at(len, z);
        bed(len, z, left, right);
        crop_t crop = i == 1 || num == 1 ? CROP_CABBAGE : crops[(int)rnd(0.0f, 5.99f)];
        crop = i == 0 && num > 2 ? (chance(0.5f) ? CROP_HEMP : CROP_BEAN) : crop;
        const int rows = spacing[crop].rows;
        for (int k = 0; k < rows; k++) {
            const float dz = 0.74f * BED_WIDTH * (((float)k + 0.5f) / (float)rows - 0.5f), dist = spacing[crop].dist;
            for (float x = -len + 0.32f + ((k & 1) ? 0.5f * dist : 0.0f); x < len - 0.25f; x += dist) {
                // some are already in the pot
                if (!chance(0.08f)) {
                    const float y = mix(left, right, 0.5f + 0.5f * x / len);
                    plant(crop, vec3(x + rnd(-0.04f, 0.04f), y + BED_HEIGHT - 0.01f, z + dz + rnd(-0.04f, 0.04f)));
                }
            }
        }
    }
}

// the gate is in the front
static void garden_fence(void) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d;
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

void garden_mesh(void) {
    if (ctx.b->style == STYLE_PLAIN) {
        herb_garden();
    } else {
        vegetables();
    }
    garden_fence();
}
