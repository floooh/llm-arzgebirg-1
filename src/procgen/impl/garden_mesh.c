// LLM maintained
// Cabbage was the most important one. Potatoes, tomatoes, maize and runner beans only came from America later.
#include "procgen/impl/garden_mesh.h"
#include "procgen/impl/building_parts.h"

#define BED_WIDTH (1.15f)
#define PATH_WIDTH (0.42f)
#define FENCE_DIST (0.55f)          // between the fence and the beds
#define BED_HEIGHT (0.16f)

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

static void plant(detail_type_t type, vec3_t p, uint32_t tint) {
    const float size = rnd(0.80f, 1.12f), turn = rnd(0.0f, 6.28f);
    add_detail(type, frame_yz44(vec3(0, 1, 0), vec3(cosf(turn), 0, sinf(turn)), p), vec3(size, size, size), tint);
}

//=== herbs ====================================================================
// between two plants
#define NUM_HERBS (NUM_DETAIL_TYPES - DETAIL_SAGE)
static const float herb_dist[NUM_DETAIL_TYPES] = {
    [DETAIL_SAGE] = 0.42f,
    [DETAIL_RUE] = 0.40f,
    [DETAIL_FENNEL] = 0.52f,
    [DETAIL_LOVAGE] = 0.60f,
    [DETAIL_MINT] = 0.30f,
    [DETAIL_IRIS] = 0.26f,
    [DETAIL_POPPY] = 0.34f,
    [DETAIL_TANSY] = 0.36f,
    [DETAIL_HYSSOP] = 0.32f,
    [DETAIL_MALLOW] = 0.42f,
    [DETAIL_YARROW] = 0.34f,
    [DETAIL_MARIGOLD] = 0.32f,
    [DETAIL_LILY] = 0.32f,
};

// raised, with boards around it
static void herb_bed(float x, float z, float hw, float hd, detail_type_t type) {
    const float y = 0.27f, t = 0.045f, dist = herb_dist[type];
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
    const int nx = (int)((2.0f * hw - 0.25f) / dist) + 1, nz = (int)((2.0f * hd - 0.25f) / dist) + 1;
    for (int i = 0; i < nx * nz; i++) {
        const float px = x + ((float)(i % nx) - 0.5f * (float)(nx - 1)) * dist + rnd(-0.05f, 0.05f);
        const float pz = z + ((float)(i / nx) - 0.5f * (float)(nz - 1)) * dist + rnd(-0.05f, 0.05f);
        if (!chance(0.06f)) {
            plant(type, vec3(px, y - 0.01f, pz), 0x808080);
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
    const int first = (int)(b->seed % NUM_HERBS);
    for (int i = 0; i < NUM * NUM; i++) {
        const int ix = i % NUM, iz = i / NUM;
        const float x = -0.5f * b->w + border + ((float)ix + 0.5f) * bw + (float)ix * path + (ix > 1 ? middle : 0.0f);
        const float z = -0.5f * b->d + border + ((float)iz + 0.5f) * bd + (float)iz * path + (iz > 1 ? middle : 0.0f);
        herb_bed(x, z, 0.5f * bw, 0.5f * bd, DETAIL_SAGE + (detail_type_t)((first + 5 * i) % NUM_HERBS));
    }
}

//=== vegetables ===============================================================
static void vegetables(void) {
    typedef struct { detail_type_t type; float dist; int rows; } crop_t;
    static const crop_t cabbage = { DETAIL_CABBAGE, 0.52f, 2 }, bean = { DETAIL_BEAN, 0.30f, 2 };
    static const crop_t onion = { DETAIL_ONION, 0.20f, 3 }, carrot = { DETAIL_CARROT, 0.22f, 3 };
    static const crop_t hemp = { DETAIL_HEMP, 0.26f, 3 }, none = { .dist = 1.0f };
    static const uint32_t greens[3] = { 0x777A6A, 0x808092, 0x8E886A };
    // cabbage in every garden, and something tall only at the back, where it doesn't take the light away
    const crop_t* crops[6] = { &onion, &carrot, &cabbage, &bean, &carrot, &none };
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, inner = b->d - 2.0f * FENCE_DIST + PATH_WIDTH;
    const int num = clampi((int)(inner / (BED_WIDTH + PATH_WIDTH)), 1, 8);
    const float step = inner / (float)num, len = hw - FENCE_DIST;
    for (int i = 0; i < num; i++) {
        const float z = -hd + FENCE_DIST + 0.5f * BED_WIDTH + step * (float)i;
        const float left = ground_at(-len, z), right = ground_at(len, z);
        bed(len, z, left, right);
        const crop_t* crop = i == 1 || num == 1 ? &cabbage : crops[(int)rnd(0.0f, 5.99f)];
        crop = i == 0 && num > 2 ? (chance(0.5f) ? &hemp : &bean) : crop;
        const int rows = crop->rows;
        for (int k = 0; k < rows; k++) {
            const float dz = 0.74f * BED_WIDTH * (((float)k + 0.5f) / (float)rows - 0.5f), dist = crop->dist;
            for (float x = -len + 0.32f + ((k & 1) ? 0.5f * dist : 0.0f); x < len - 0.25f; x += dist) {
                // some are already in the pot
                if (!chance(0.08f)) {
                    const float y = mix(left, right, 0.5f + 0.5f * x / len);
                    const uint32_t tint = crop == &cabbage ? greens[rng_int(&ctx.rng, 3)] : 0x808080;
                    const vec3_t pos =
                        vec3(x + rnd(-0.04f, 0.04f), y + BED_HEIGHT - 0.01f, z + dz + rnd(-0.04f, 0.04f));
                    plant(crop->type, pos, shade(tint, 0.15f));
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
