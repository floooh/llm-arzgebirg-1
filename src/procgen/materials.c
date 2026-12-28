// LLM maintained
#include <stdlib.h>
#include "procgen/materials.h"
#include "base/noise.h"

#define SIZE (512)
#define NUM_MIPS (10)

typedef struct {
    vec3_t color;       // linear
    float height;       // in about 1/10 of the texture size
    float ao;
} texel_t;

static struct {
    uint8_t* color;
    uint8_t* normal;
    size_t layer_size;  // of the first mip level
    material_views_t views;
} state;

static texel_t texels[SIZE * SIZE];

// noise which repeats at the border of the texture, 'freq' is a power of two
static float tnoise(float u, float v, int freq, int seed) {
    return noise2_tiled(u * (float)freq, v * (float)freq, freq, freq, seed);
}

static float tfbm(float u, float v, int freq, int octaves, int seed) {
    float sum = 0.0f, amp = 0.5f;
    for (int i = 0; i < octaves; i++) {
        sum += amp * tnoise(u, v, freq, seed + i);
        freq *= 2;
        amp *= 0.5f;
    }
    return sum;
}

typedef struct { float edge, id, dist, dx, dy; } cells_t;

// irregular cells: distance to the border, a random number for each cell, and the position in it
static cells_t cells(float u, float v, int nx, int ny, float jitter, int seed) {
    const float x = u * (float)nx, y = v * (float)ny;
    const int ix = (int)floorf(x), iy = (int)floorf(y);
    float d1 = 1e6f, d2 = 1e6f;
    float dx = 0.0f, dy = 0.0f;
    uint32_t id = 0;
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            const int cx = ((ix + i) % nx + nx) % nx, cy = ((iy + j) % ny + ny) % ny;
            const uint32_t h = hash3(cx, cy, seed);
            const float px = (float)(ix + i) + 0.5f + jitter * (hash_float(h) - 0.5f);
            const float py = (float)(iy + j) + 0.5f + jitter * (hash_float(hash_u32(h)) - 0.5f);
            const float d = sqrtf((px - x) * (px - x) + (py - y) * (py - y));
            if (d < d1) {
                d2 = d1;
                d1 = d;
                dx = x - px;
                dy = y - py;
                id = h;
            } else if (d < d2) {
                d2 = d;
            }
        }
    }
    return (cells_t){ .edge = d2 - d1, .id = hash_float(hash_u32(id + 77)), .dist = d1, .dx = dx, .dy = dy };
}

static vec3_t rgb(uint32_t c) {
    return srgb_to_linear(c);
}

static texel_t tex_grass(float u, float v) {
    // short blades in random directions
    float blades = 0.0f;
    for (int i = 0; i < 3; i++) {
        const float a = tnoise(u, v, 8, 10 + i) * 0.05f;
        const float n = tnoise(u + a, v + a * 0.7f, 64 << (i & 1), 20 + i) * (i == 1 ? 0.6f : 1.0f);
        blades = fmaxf(blades, 1.0f - fabsf(n) * 2.6f);
    }
    const float large = tfbm(u, v, 4, 4, 30);
    const float dry = smooth(0.1f, 0.5f, tfbm(u, v, 8, 3, 35));
    vec3_t c = vm_lerp(rgb(0x282E1D), rgb(0x454830), sat(blades * 0.8f + large * 0.5f));
    c = vm_lerp(c, rgb(0x675C42), 0.70f * dry);
    return (texel_t){ .color = c, .height = 0.10f * blades + 0.10f * large, .ao = 0.55f + 0.45f * blades };
}

static texel_t tex_forest(float u, float v) {
    // needles, old leaves and small twigs, the moss is added by terrain.glsl
    const float a = tfbm(u, v, 32, 3, 40), b = tfbm(u, v, 4, 4, 45);
    const cells_t leaf = cells(u + 0.02f * a, v + 0.02f * b, 38, 38, 0.9f, 50);
    const float needles = 1.0f - sat(fabsf(tnoise(u + 0.03f * b, v, 128, 52)) * 3.0f);
    vec3_t c = vm_lerp(rgb(0x1E1A16), rgb(0x3A3229), sat(0.5f + a));
    c = vm_lerp(
        c, vm_lerp(rgb(0x342C24), rgb(0x6B5B49), hash_float((uint32_t)(leaf.id * 65535.0f))), leaf.id > 0.30f ? smooth(0.05f, 0.2f, leaf.edge) : 0.0f
    );
    c = vm_lerp(c, rgb(0x5C4B3A), 0.3f * needles);
    return (texel_t){ .color = c,
                      .height = 0.10f * leaf.id * smooth(0.0f, 0.3f, leaf.edge) + 0.16f * b + 0.05f * needles,
                      .ao = 0.6f + 0.4f * smooth(0.0f, 0.25f, leaf.edge) };
}

static texel_t tex_soil(float u, float v) {
    const float a = tfbm(u, v, 8, 5, 60), b = tfbm(u, v, 32, 3, 66);
    const cells_t clod = cells(u + 0.03f * a, v + 0.03f * b, 18, 18, 0.95f, 68);
    const float lump = smooth(0.0f, 0.5f, clod.edge) * (0.4f + 0.6f * clod.id);
    const vec3_t c = vm_lerp(rgb(0x2C2620), rgb(0x524940), sat(0.35f + 0.5f * lump + 0.6f * b));
    return (texel_t){ .color = c, .height = 0.32f * lump + 0.2f * a, .ao = 0.5f + 0.5f * lump };
}

static texel_t tex_road(float u, float v) {
    // packed earth with small stones
    const float a = tfbm(u, v, 4, 5, 70), b = tfbm(u, v, 64, 2, 76);
    // not round, and in very different sizes, otherwise it looks like a pattern of dots
    const float bend = 0.13f * tnoise(u, v, 64, 79) + 0.07f * tnoise(u, v, 128, 80);
    const cells_t big = cells(u + 0.01f * a, v, 13, 13, 1.0f, 78), s = cells(u, v + 0.01f * a, 46, 46, 1.0f, 81);
    const float size = 0.10f + 1.3f * fmaxf(big.id - 0.72f, 0.0f);
    const float large = big.id > 0.72f ? smooth(size, size - 0.10f, big.dist + bend) : 0.0f;
    const float small = s.id > 0.45f ? smooth(0.42f, 0.22f, s.dist + bend) * (0.4f + 0.6f * s.id) : 0.0f;
    const vec3_t earth = vm_lerp(rgb(0x37312A), rgb(0x5A5145), sat(0.5f + 0.7f * a + 0.35f * b));
    const float hue = hash_float(hash2((int)(s.id * 9999.0f), 5));
    vec3_t c = vm_lerp(earth, vm_lerp(rgb(0x4A453E), rgb(0x6E675C), hue), small);
    c = vm_lerp(c, vm_lerp(rgb(0x4E4B47), rgb(0x716B62), sat(0.5f + b + 3.0f * (big.id - 0.86f))), 0.85f * large);
    const float stone = fmaxf(large, 0.6f * small);
    return (texel_t){ .color = c, .height = 0.12f * stone + 0.12f * a + 0.03f * b, .ao = 0.82f + 0.18f * stone };
}

static texel_t tex_pebbles(float u, float v) {
    // the larger stones are above the smaller ones
    static const struct { int num; float min, size; } sizes[3] = {
        { 52, 0.10f, 0.50f }, { 25, 0.42f, 0.48f }, { 11, 0.62f, 0.44f },
    };
    const float a = tfbm(u, v, 8, 4, 140), b = tfbm(u, v, 64, 2, 145);
    texel_t t = { .color = vm_lerp(rgb(0x2B261F), rgb(0x4A4236), sat(0.5f + a + b)), .height = 0.04f * a, .ao = 0.45f };
    for (int i = 0; i < 3; i++) {
        const float bend = 0.10f * tnoise(u, v, 32 << (i == 0), 150 + i);
        const cells_t s = cells(u, v, sizes[i].num, sizes[i].num, 0.95f, 155 + i);
        const float r = sizes[i].size * (0.65f + 0.35f * s.id), d = (s.dist + bend) / r;
        if (s.id < sizes[i].min || d >= 1.0f) {
            continue;
        }
        const float hue = hash_float(hash2((int)(s.id * 65535.0f), i)), top = sqrtf(1.0f - d * d);
        vec3_t c = vm_lerp(rgb(0x4B4740), rgb(0x7D766A), hue);
        c = hue > 0.93f ? rgb(0xA39D90) : (hue < 0.12f ? rgb(0x6A5038) : c);
        t.color = vm_mul(c, 0.82f + 0.30f * b + 0.18f * top);
        t.height = (0.05f + 0.07f * (float)i) * (0.3f + 0.7f * top);
        t.ao = 0.45f + 0.55f * smooth(0.0f, 0.7f, top);
    }
    return t;
}

// blocks with a flat surface, each one is tilted into another direction
static float facet(const cells_t* c) {
    const float a = 40.0f * c->id;
    return c->id + 0.9f * (cosf(a) * c->dx + sinf(a) * c->dy);
}

static texel_t tex_rock(float u, float v) {
    // Gneiss and mica schist: thin layers along u, broken into blocks with sharp edges. Nearly black, because the
    // surface is old and full of lichen.
    const float warp = tfbm(u, v, 4, 4, 80);
    const float bend = v + 0.035f * warp;
    const cells_t block = cells(u + 0.03f * warp, bend, 3, 9, 1.0f, 87);
    const cells_t chip = cells(u + 0.02f * warp, bend, 9, 32, 1.0f, 88);
    const float layers = tnoise(u + 0.3f * warp, bend, 8, 85) + tnoise(u, bend + 0.01f * warp, 64, 86);
    const float fine = tfbm(u, v, 64, 3, 89);
    const float crack = smooth(0.0f, 0.05f, block.edge), split = smooth(0.0f, 0.10f, chip.edge);
    const float light = sat(0.30f + 0.35f * block.id + 0.30f * (chip.id - 0.5f) + 0.22f * layers + 0.5f * fine);
    vec3_t c = vm_lerp(rgb(0x1F1F1D), rgb(0x55514A), light);
    const float lichen = smooth(0.22f, 0.40f, tfbm(u, v, 16, 4, 91));
    c = vm_lerp(c, rgb(0x6A6B60), 0.45f * lichen);
    const float moss = smooth(0.05f, 0.35f, tfbm(u, v, 4, 5, 93) + 0.25f * (1.0f - split));
    c = vm_lerp(c, rgb(0x23290F), 0.6f * moss);
    c = vm_mul(c, (0.55f + 0.45f * crack) * (0.75f + 0.25f * split));
    // each block has its own height, so the edges are sharp
    return (texel_t){
        .color = c,
        .height = 0.60f * facet(&block) + 0.20f * facet(&chip) - 0.10f * (1.0f - crack) + 0.05f * layers + 0.06f * fine,
        .ao = (0.60f + 0.40f * crack) * (0.80f + 0.20f * split),
    };
}

static texel_t tex_straw(float u, float v) {
    // rows of stalks along v
    const float wave = 0.01f * tnoise(u, v, 8, 100);
    const float row = 0.5f + 0.5f * cosf((u + wave) * 2.0f * VECMATH_PI * 14.0f);
    const float stalks = 1.0f - sat(fabsf(noise2_tiled((u + wave) * 128.0f, v * 16.0f, 128, 16, 102)) * 2.2f);
    const float n = tfbm(u, v, 16, 3, 104);
    const float straw = sat(row * 0.8f + 0.5f * stalks - 0.25f);
    const vec3_t c = vm_lerp(rgb(0x483E31), vm_lerp(rgb(0x776C54), rgb(0x968C74), sat(stalks + n)), straw);
    return (texel_t){ .color = c, .height = 0.35f * straw + 0.05f * n, .ao = 0.5f + 0.5f * straw };
}

static texel_t tex_cobble(float u, float v) {
    const cells_t s = cells(u + 0.008f * tnoise(u, v, 8, 110), v, 13, 13, 0.62f, 111);
    const float stone = smooth(0.04f, 0.30f, s.edge), n = tfbm(u, v, 32, 3, 112);
    const vec3_t c = vm_lerp(rgb(0x54473A), vm_lerp(rgb(0x6F6B64), rgb(0x9A9284), sat(s.id + 0.5f * n)), stone);
    return (texel_t){ .color = c, .height = 0.45f * sqrtf(stone) + 0.05f * n, .ao = 0.4f + 0.6f * stone };
}

static texel_t tex_masonry(float u, float v) {
    // rubble in rough courses
    const float wu = u + 0.012f * tnoise(u, v, 8, 120), wv = v + 0.012f * tnoise(u, v, 8, 121);
    const int row = (int)floorf(wv * 11.0f);
    const cells_t s = cells(wu + 0.37f * hash_float(hash2(((row % 11) + 11) % 11, 5)), wv, 7, 11, 0.5f, 123);
    const float stone = smooth(0.03f, 0.16f, s.edge), n = tfbm(u, v, 32, 4, 125);
    vec3_t c = vm_lerp(rgb(0x6D675D), rgb(0xA0968A), sat(s.id + 0.5f * n));
    c = vm_lerp(c, rgb(0x8A7358), s.id > 0.8f ? 0.5f : 0.0f);
    c = vm_lerp(rgb(0xA59C88), c, stone);
    c = vm_mul(c, 0.85f + 0.3f * tfbm(u, v, 2, 3, 127));
    return (texel_t){ .color = c, .height = 0.30f * stone + 0.07f * n * stone, .ao = 0.6f + 0.4f * stone };
}

static texel_t tex_plaster(float u, float v) {
    const float a = tfbm(u, v, 2, 5, 130), b = tfbm(u, v, 32, 3, 136);
    vec3_t c = vm_lerp(rgb(0xB9AC90), rgb(0xDDD3BA), sat(0.6f + 0.8f * a + 0.2f * b));
    c = vm_lerp(c, rgb(0x9B8560), smooth(0.25f, 0.5f, tfbm(u, v, 8, 4, 139)));
    return (texel_t){ .color = c, .height = 0.05f * a + 0.03f * b, .ao = 1.0f };
}

static vec3_t wood(float along, float across, float id, uint32_t dark, uint32_t light) {
    // weathered: gray with brown grain
    const float grain = noise2_tiled(across * 64.0f, along * 4.0f, 64, 4, 140 + (int)(id * 50.0f));
    const float fine = noise2_tiled(across * 128.0f, along * 8.0f, 128, 8, 145);
    return vm_lerp(rgb(dark), rgb(light), sat(0.25f + 0.5f * id + 0.35f * grain + 0.25f * fine));
}

static texel_t tex_planks(float u, float v) {
    const float x = u * 11.0f, f = x - floorf(x), id = hash_float(hash2((int)floorf(x), 150));
    const float gap = smooth(0.0f, 0.06f, fminf(f, 1.0f - f));
    vec3_t c = wood(v + id, u, id, 0x40362C, 0x7E7264);
    c = vm_mul(c, 0.25f + 0.75f * gap);
    return (texel_t){ .color = c, .height = 0.16f * gap + 0.06f * id, .ao = 0.4f + 0.6f * gap };
}

static texel_t tex_logs(float u, float v) {
    // round logs on top of each other, with moss or clay in between
    const float y = v * 9.0f, f = y - floorf(y), id = hash_float(hash2((int)floorf(y), 155));
    const float round = sqrtf(sat(1.0f - (2.0f * f - 1.0f) * (2.0f * f - 1.0f)));
    vec3_t c = wood(u + id, v, id, 0x3F2F20, 0x86684A);
    c = vm_lerp(rgb(0x6E6046), c, smooth(0.15f, 0.45f, round));
    c = vm_mul(c, 0.45f + 0.55f * round);
    return (texel_t){ .color = c, .height = 0.75f * round, .ao = 0.4f + 0.6f * round };
}

static texel_t tex_framework(float u, float v) {
    // two bays with posts, rails and a brace, clay and lime in between
    const float wx = u + 0.004f * tnoise(u, v, 8, 160), wy = v + 0.004f * tnoise(u, v, 8, 161);
    const float px = fabsf(wx * 2.0f - floorf(wx * 2.0f) - 0.5f) * 0.5f;      // distance to the middle of a bay
    const float py = fabsf(wy * 2.0f - floorf(wy * 2.0f) - 0.5f) * 0.5f;
    const float post = 0.25f - px, rail = 0.25f - py;
    const float bx = wx * 2.0f - floorf(wx * 2.0f), by = wy;
    const float brace = wx < 0.5f ? fabsf(bx - by) * 0.35f : 1.0f;
    const float d = fminf(fminf(post, rail), brace);
    const float beam = smooth(0.042f, 0.036f, d);
    const texel_t wall = tex_plaster(u, v);
    const bool vertical = post < rail;
    const vec3_t oak = wood(vertical ? v : u, vertical ? u : v, 0.3f, 0x35261A, 0x6B5038);
    vec3_t c = vm_lerp(vm_mul(wall.color, 0.95f), oak, beam);
    c = vm_mul(c, 1.0f - 0.35f * smooth(0.055f, 0.042f, d) * (1.0f - beam));
    return (texel_t){ .color = c,
                      .height = 0.20f * beam + wall.height * (1.0f - beam),
                      .ao = 0.7f + 0.3f * smooth(0.036f, 0.07f, fabsf(d - 0.03f)) };
}

static texel_t tex_shingles(float u, float v) {
    const float y = v * 14.0f;
    const int row = (int)floorf(y);
    const float fy = y - floorf(y);
    const float x = u * 22.0f + 0.5f * (float)(row & 1) + 0.2f * hash_float(hash2(row, 170));
    const int col = (int)floorf(x);
    const float fx = x - floorf(x);
    const uint32_t h = hash3(((col % 22) + 22) % 22, row, 171);
    const float id = hash_float(h), len = 0.10f * hash_float(hash_u32(h));
    // each shingle covers the upper part of the one below
    const float gap = smooth(0.0f, 0.07f, fminf(fx, 1.0f - fx)) * smooth(0.0f, 0.10f, fy - len);
    vec3_t c = wood(v * 3.0f + id, u + id, id, 0x3A322A, 0x726960);
    c = vm_lerp(c, rgb(0x444A2C), 0.6f * smooth(0.1f, 0.45f, tfbm(u, v, 4, 4, 173)));
    c = vm_mul(c, (0.35f + 0.65f * gap) * (0.8f + 0.35f * (1.0f - fy)));
    return (texel_t){ .color = c, .height = 0.32f * (1.0f - fy) * gap + 0.05f * id, .ao = 0.45f + 0.55f * gap };
}

static texel_t tex_thatch(float u, float v) {
    const float bend = 0.02f * tnoise(u, v, 8, 180);
    const float reed = noise2_tiled((u + bend) * 128.0f, v * 8.0f, 128, 8, 181),
                fine = noise2_tiled(u * 256.0f, v * 16.0f, 256, 16, 182);
    const float y = v * 5.0f + 0.12f * tnoise(u, v, 8, 183), fy = y - floorf(y);
    const float step = smooth(0.0f, 0.15f, fy);
    vec3_t c = vm_lerp(rgb(0x453D31), rgb(0x807561), sat(0.5f + 0.5f * reed + 0.35f * fine));
    c = vm_lerp(c, rgb(0x43492B), 0.8f * smooth(0.0f, 0.4f, tfbm(u, v, 4, 4, 185)));
    c = vm_mul(c, 0.6f + 0.4f * step);
    return (texel_t){ .color = c, .height = 0.18f * (1.0f - fy) * step + 0.10f * reed, .ao = 0.6f + 0.4f * step };
}

// The bark textures show 1 x 1 m, colors and patterns are from photos of each species.

// small round scales, reddish brown. Only old trees have some grey spots.
static texel_t tex_spruce(float u, float v) {
    const float n = tfbm(u, v, 32, 4, 195), warp = 0.04f * tfbm(u, v, 8, 4, 190);
    const cells_t s = cells(u + warp + 0.03f * n, v + warp - 0.03f * n, 24, 19, 1.0f, 193);
    // the scales are only visible by their relief, the color changes in larger spots
    const float scale = smooth(0.0f, 0.35f, s.edge + 0.5f * n);
    vec3_t c = vm_lerp(rgb(0x493A30), rgb(0x695446), sat(0.35f + 0.15f * s.id + 1.3f * n));
    c = vm_lerp(c, rgb(0x604839), 0.55f * smooth(0.0f, 0.3f, tfbm(u, v, 4, 5, 197)));
    c = vm_lerp(c, rgb(0x716A5C), 0.35f * smooth(0.15f, 0.40f, tfbm(u, v, 4, 5, 196)));
    c = vm_lerp(vm_mul(c, 0.55f), c, scale);
    return (texel_t){ .color = c, .height = 0.14f * scale + 0.10f * s.id + 0.20f * n, .ao = 0.75f + 0.25f * scale };
}

static texel_t tex_beech(float u, float v) {
    const float a = tfbm(u, v, 4, 5, 200), wrinkles = noise2_tiled(u * 4.0f, v * 32.0f, 4, 32, 206);
    vec3_t c = vm_lerp(rgb(0x46453E), rgb(0x65635A), sat(0.5f + 0.7f * a + 0.15f * wrinkles));
    // lichens, and scars of old branches
    c = vm_lerp(c, rgb(0x6F7166), 0.5f * smooth(0.12f, 0.35f, tfbm(u, v, 8, 4, 208)));
    const cells_t s = cells(u, v, 3, 2, 0.8f, 209);
    const float scar = s.id > 0.6f ? smooth(0.10f, 0.05f, s.dist) : 0.0f;
    c = vm_lerp(c, rgb(0x34322E), 0.7f * scar);
    return (texel_t){ .color = c, .height = 0.03f * wrinkles + 0.05f * a - 0.05f * scar, .ao = 1.0f - 0.3f * scar };
}

// grey, broken into small plates with corners
static texel_t tex_fir(float u, float v) {
    const float n = tfbm(u, v, 32, 3, 212), warp = 0.025f * tfbm(u, v, 8, 4, 210);
    const cells_t s = cells(u + warp + 0.012f * n, v - warp + 0.012f * n, 18, 13, 0.80f, 211);
    const float plate = smooth(0.0f, 0.20f, s.edge + 0.15f * n);
    vec3_t c = vm_lerp(rgb(0x47433B), rgb(0x645F54), sat(0.25f + 0.5f * s.id + 1.0f * n));
    c = vm_lerp(c, rgb(0x74756A), 0.5f * smooth(0.10f, 0.35f, tfbm(u, v, 4, 4, 213)));
    // some parts are still smooth
    const float cracks = smooth(-0.30f, 0.10f, tfbm(u, v, 4, 4, 214));
    c = vm_lerp(c, rgb(0x332E28), 0.65f * cracks * (1.0f - plate));
    return (texel_t){
        .color = c, .height = 0.20f * plate * cracks + 0.10f * n, .ao = 1.0f - 0.35f * cracks * (1.0f - plate),
    };
}

// long ridges and deep furrows
static texel_t tex_oak(float u, float v) {
    // noise is 0 along winding lines, stretched they look like furrows which split and join again
    const float n = tfbm(u, v, 32, 3, 222), warp = 0.05f * tfbm(u, v, 4, 4, 220);
    const float a = fabsf(noise2_tiled((u + warp) * 16.0f, v * 4.0f, 16, 4, 221) + 0.18f * n);
    const float b = fabsf(noise2_tiled((u - warp) * 32.0f, v * 8.0f, 32, 8, 224) + 0.18f * n);
    const float ridge = smooth(0.0f, 0.24f, a) * mix(0.45f, 1.0f, smooth(0.0f, 0.22f, b));
    vec3_t c = vm_lerp(rgb(0x544A40), rgb(0x786D60), sat(0.35f + 0.8f * n + 0.6f * a));
    c = vm_lerp(c, rgb(0x74776A), 0.5f * smooth(0.10f, 0.35f, tfbm(u, v, 4, 4, 223)));
    c = vm_lerp(rgb(0x2A231D), c, ridge);
    return (texel_t){ .color = c, .height = 0.55f * ridge + 0.12f * n, .ao = 0.50f + 0.50f * ridge };
}

// white, with thin dark lines around the trunk and black, rough patches
static texel_t tex_birch(float u, float v) {
    const float a = tfbm(u, v, 4, 4, 230), n = tfbm(u, v, 32, 3, 231);
    vec3_t c = vm_lerp(rgb(0x827E72), rgb(0xA3A095), sat(0.55f + 0.8f * a));
    c = vm_lerp(c, rgb(0xA08672), 0.35f * smooth(0.15f, 0.4f, tfbm(u, v, 8, 3, 232)));
    const float lines = smooth(0.42f, 0.62f, noise2_tiled(u * 16.0f, v * 64.0f, 16, 64, 233) + 0.3f * a);
    c = vm_lerp(c, rgb(0x3F3933), 0.75f * lines);
    const cells_t s = cells(u + 0.02f * n, v, 4, 5, 0.9f, 234);
    const float black = s.id > 0.55f ? smooth(0.30f, 0.20f, s.dist + 0.35f * n) : 0.0f;
    c = vm_lerp(c, vm_lerp(rgb(0x1D1A17), rgb(0x3E3831), sat(0.5f + 2.0f * n)), black);
    return (texel_t){ .color = c, .height = 0.08f * a - 0.03f * lines + black * (0.15f + 0.4f * n), .ao = 1.0f };
}

// large plates of thin layers, the color is multiplied with orange in the upper part of the tree
static texel_t tex_pine(float u, float v) {
    const float n = tfbm(u, v, 32, 4, 243), warp = 0.025f * tfbm(u, v, 8, 3, 240);
    const float a = fabsf(noise2_tiled((u + warp) * 8.0f, v * 2.0f, 8, 2, 241) + 0.25f * n);
    const float b = fabsf(noise2_tiled((u - warp) * 8.0f, v * 8.0f, 8, 8, 244) + 0.25f * n);
    const float plate = smooth(0.0f, 0.20f, a) * mix(0.6f, 1.0f, smooth(0.0f, 0.12f, b));
    // thin layers with curved borders
    const float layers = tfbm(u, v, 8, 4, 242) * 9.0f, step = layers - floorf(layers);
    vec3_t c = vm_lerp(rgb(0x5F5249), rgb(0x827265), sat(0.35f + 0.35f * step + 0.9f * n));
    c = vm_lerp(rgb(0x37302A), c, plate);
    return (texel_t){
        .color = c, .height = 0.45f * plate + 0.06f * step + 0.12f * n, .ao = 0.55f + 0.45f * plate,
    };
}

// grey, the old bark falls off in flat pieces and leaves lighter, reddish spots
static texel_t tex_maple(float u, float v) {
    const float n = tfbm(u, v, 32, 4, 252), warp = 0.06f * tfbm(u, v, 8, 4, 250);
    const cells_t s = cells(u + warp + 0.03f * n, v + warp - 0.03f * n, 10, 6, 1.0f, 251);
    const float border = smooth(0.0f, 0.10f, s.edge + 0.3f * n), gone = s.id > 0.70f ? border : 0.0f;
    vec3_t c = vm_lerp(rgb(0x514E44), rgb(0x6A675A), sat(0.45f + 1.3f * n));
    c = vm_lerp(c, rgb(0x71664F), 0.6f * gone);
    c = vm_lerp(c, rgb(0x82857A), 0.7f * smooth(0.06f, 0.24f, tfbm(u, v, 8, 5, 253)));
    c = vm_lerp(vm_mul(c, 0.72f), c, border);
    return (texel_t){ .color = c, .height = 0.10f * border - 0.08f * gone + 0.16f * n, .ao = 0.85f + 0.15f * border };
}

// light grey-green, with rows of dark spots which have the shape of a diamond
static texel_t tex_aspen(float u, float v) {
    const float a = tfbm(u, v, 4, 4, 260), n = tfbm(u, v, 32, 3, 261);
    vec3_t c = vm_lerp(rgb(0x6C6C5E), rgb(0x908E7E), sat(0.5f + 0.8f * a + 0.4f * n));
    c = vm_lerp(c, rgb(0x676C4C), 0.4f * smooth(0.05f, 0.35f, tfbm(u, v, 4, 3, 262)));
    enum { COLUMNS = 9, ROWS = 14 };
    const float x = u * COLUMNS + 0.10f * n, y = v * ROWS + 0.10f * n;
    const int col = (int)floorf(x), row = (int)floorf(y);
    const uint32_t h = hash3((col + COLUMNS) % COLUMNS, (row + ROWS) % ROWS, 263), h2 = hash_u32(h);
    const float dx = fabsf(x - floorf(x) - 0.35f - 0.3f * hash_float(h));
    const float dy = fabsf(y - floorf(y) - 0.35f - 0.3f * hash_float(h2));
    const float size = mix(0.4f, 1.0f, hash_float(hash_u32(h2)));
    const float spot = smooth(1.15f, 0.75f, dx / (0.33f * size) + dy / (0.24f * size));
    c = vm_lerp(c, rgb(0x35312A), 0.85f * spot);
    return (texel_t){ .color = c, .height = 0.06f * a + 0.08f * n + 0.10f * spot, .ao = 1.0f - 0.25f * spot };
}

typedef texel_t (*texel_func_t)(float u, float v);
static const texel_func_t funcs[NUM_MATERIALS] = {
    [MATERIAL_GRASS] = tex_grass,       [MATERIAL_FOREST] = tex_forest,   [MATERIAL_SOIL] = tex_soil,
    [MATERIAL_ROAD] = tex_road,         [MATERIAL_ROCK] = tex_rock,       [MATERIAL_STRAW] = tex_straw,
    [MATERIAL_COBBLE] = tex_cobble,     [MATERIAL_MASONRY] = tex_masonry, [MATERIAL_PLASTER] = tex_plaster,
    [MATERIAL_PLANKS] = tex_planks,     [MATERIAL_LOGS] = tex_logs,       [MATERIAL_FRAMEWORK] = tex_framework,
    [MATERIAL_SHINGLES] = tex_shingles, [MATERIAL_THATCH] = tex_thatch,   [MATERIAL_SPRUCE] = tex_spruce,
    [MATERIAL_BEECH] = tex_beech,       [MATERIAL_FIR] = tex_fir,         [MATERIAL_OAK] = tex_oak,
    [MATERIAL_BIRCH] = tex_birch,       [MATERIAL_PINE] = tex_pine,       [MATERIAL_MAPLE] = tex_maple,
    [MATERIAL_ASPEN] = tex_aspen,
    [MATERIAL_PEBBLES] = tex_pebbles,
};

static size_t mip_offset(int mip) {
    size_t res = 0;
    for (int i = 0; i < mip; i++) {
        res += (state.layer_size >> (2 * i)) * NUM_MATERIALS;
    }
    return res;
}

static uint8_t* layer_ptr(uint8_t* base, int mip, int layer) {
    return base + mip_offset(mip) + (size_t)layer * (state.layer_size >> (2 * mip));
}

static void downsample(uint8_t* base, int layer) {
    for (int mip = 1; mip < NUM_MIPS; mip++) {
        const int size = SIZE >> mip;
        const uint8_t* src = layer_ptr(base, mip - 1, layer);
        uint8_t* dst = layer_ptr(base, mip, layer);
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                for (int c = 0; c < 4; c++) {
                    const uint8_t* s = &src[(2 * y * 2 * size + 2 * x) * 4 + c];
                    dst[(y * size + x) * 4 + c] =
                        (uint8_t)((s[0] + s[4] + s[2 * size * 4] + s[2 * size * 4 + 4] + 2) / 4);
                }
            }
        }
    }
}

static void generate(int layer) {
    float lo = 1e6f, hi = -1e6f;
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            const texel_t t = funcs[layer](((float)x + 0.5f) / SIZE, ((float)y + 0.5f) / SIZE);
            texels[y * SIZE + x] = t;
            lo = fminf(lo, t.height);
            hi = fmaxf(hi, t.height);
        }
    }
    uint8_t* color = layer_ptr(state.color, 0, layer);
    uint8_t* normal = layer_ptr(state.normal, 0, layer);
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            const texel_t* t = &texels[y * SIZE + x];
            const float hx =
                texels[y * SIZE + ((x + 1) & (SIZE - 1))].height - texels[y * SIZE + ((x - 1) & (SIZE - 1))].height;
            const float hy =
                texels[((y + 1) & (SIZE - 1)) * SIZE + x].height - texels[((y - 1) & (SIZE - 1)) * SIZE + x].height;
            const vec3_t n = vm_normalize(vec3(-hx * 9.0f, -hy * 9.0f, 1.0f));
            uint8_t* c = &color[(y * SIZE + x) * 4];
            c[0] = to_u8(powf(sat(t->color.x), 1.0f / 2.2f));
            c[1] = to_u8(powf(sat(t->color.y), 1.0f / 2.2f));
            c[2] = to_u8(powf(sat(t->color.z), 1.0f / 2.2f));
            c[3] = to_u8((t->height - lo) / (hi - lo));
            uint8_t* o = &normal[(y * SIZE + x) * 4];
            o[0] = to_u8(0.5f + 0.5f * n.x);
            o[1] = to_u8(0.5f + 0.5f * n.y);
            o[2] = to_u8(t->ao);
            o[3] = 255;
        }
    }
    downsample(state.color, layer);
    downsample(state.normal, layer);
}

static sg_view make_texture(uint8_t* data, const char* label) {
    const sg_image img = sg_make_image(&(sg_image_desc){
        .type = SG_IMAGETYPE_ARRAY,
        .width = SIZE,
        .height = SIZE,
        .num_slices = NUM_MATERIALS,
        .num_mipmaps = NUM_MIPS,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .data = { data, mip_offset(NUM_MIPS) },
        .label = label,
    });
    free(data);
    return sg_make_view(&(sg_view_desc){ .texture.image = img, .label = label });
}

void materials_init(int step) {
    if (step == 0) {
        state.layer_size = SIZE * SIZE * 4;
        state.color = malloc(mip_offset(NUM_MIPS));
        state.normal = malloc(mip_offset(NUM_MIPS));
    }
    if (step < NUM_MATERIALS) {
        generate(step);
    } else {
        state.views.color = make_texture(state.color, "material-colors");
        state.views.normal = make_texture(state.normal, "material-normals");
    }
}

const char* materials_step_name(int step) {
    static const char* names[MATERIALS_NUM_STEPS] = {
        [MATERIAL_GRASS] = "grass", [MATERIAL_FOREST] = "forest floor", [MATERIAL_SOIL] = "soil",
        [MATERIAL_ROAD] = "road", [MATERIAL_ROCK] = "rock", [MATERIAL_STRAW] = "straw",
        [MATERIAL_COBBLE] = "cobblestones", [MATERIAL_MASONRY] = "masonry", [MATERIAL_PLASTER] = "plaster",
        [MATERIAL_PLANKS] = "planks", [MATERIAL_LOGS] = "logs", [MATERIAL_FRAMEWORK] = "half-timbered wall",
        [MATERIAL_SHINGLES] = "shingles", [MATERIAL_THATCH] = "thatch", [MATERIAL_SPRUCE] = "bark of a spruce",
        [MATERIAL_BEECH] = "bark of a beech", [MATERIAL_FIR] = "bark of a fir", [MATERIAL_OAK] = "bark of an oak",
        [MATERIAL_BIRCH] = "bark of a birch", [MATERIAL_PINE] = "bark of a pine",
        [MATERIAL_MAPLE] = "bark of a maple", [MATERIAL_ASPEN] = "bark of an aspen",
        [MATERIAL_PEBBLES] = "pebbles",
        [NUM_MATERIALS] = "upload to the GPU",
    };
    return names[step];
}

material_views_t materials_views(void) {
    return state.views;
}
