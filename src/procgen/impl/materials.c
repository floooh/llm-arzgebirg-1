// LLM maintained
#include <stdlib.h>
#include "procgen/materials.h"
#include "base/noise.h"
#include "base/srgb.h"

#define SIZE (512)
#define NUM_MIPS (10)
#define LAYER_SIZE ((size_t)(SIZE * SIZE * 4))     // of the first mip level

typedef struct {
    vec3_t color;       // linear
    float height;       // in about 1/10 of the texture size
    float ao;
} texel_t;

static struct {
    pixels_t color, normal;
    texel_t* texels;    // of the current material
} state;

// the current pixel
static struct {
    float u[SIZE];
    float v;
    int x;
} pixel;

// Most noise is needed at the position of the pixel, this is a lot faster for a whole row.
#define NUM_ROWS (64)
typedef struct {
    float v;
    int freq, octaves, seed;        // 0 octaves: only noise
    float values[SIZE];
} noise_row_t;

static float row_noise(int freq, int octaves, int seed) {
    static noise_row_t rows[NUM_ROWS];
    static float noise[SIZE];
    noise_row_t* r = &rows[seed % NUM_ROWS];
    if (r->v != pixel.v || r->freq != freq || r->octaves != octaves || r->seed != seed) {
        r->v = pixel.v;
        r->freq = freq;
        r->octaves = octaves;
        r->seed = seed;
        if (octaves == 0) {
            noise2_tiled_row(pixel.u, (float)freq, pixel.v * (float)freq, SIZE, freq, freq, seed, r->values);
            return r->values[pixel.x];
        }
        float amp = 0.5f;
        for (int k = 0; k < octaves; k++) {
            noise2_tiled_row(pixel.u, (float)freq, pixel.v * (float)freq, SIZE, freq, freq, seed + k, noise);
            for (int i = 0; i < SIZE; i++) {
                r->values[i] = (k > 0 ? r->values[i] : 0.0f) + amp * noise[i];
            }
            freq *= 2;
            amp *= 0.5f;
        }
    }
    return r->values[pixel.x];
}

static bool is_pixel(float u, float v) {
    return u == pixel.u[pixel.x] && v == pixel.v;
}

// noise which repeats at the border of the texture, 'freq' is a power of two
static float tnoise(float u, float v, int freq, int seed) {
    if (is_pixel(u, v)) {
        return row_noise(freq, 0, seed);
    }
    return noise2_tiled(u * (float)freq, v * (float)freq, freq, freq, seed);
}

// fractal Brownian motion: several octaves of tnoise(), each one is finer and weaker than the one before
static float tfbm(float u, float v, int freq, int octaves, int seed) {
    if (is_pixel(u, v)) {
        return row_noise(freq, octaves, seed);
    }
    float sum = 0.0f, amp = 0.5f;
    for (int i = 0; i < octaves; i++) {
        sum += amp * tnoise(u, v, freq, seed + i);
        freq *= 2;
        amp *= 0.5f;
    }
    return sum;
}

typedef struct {
    float edge, id, dist, dx, dy;
    float to_x, to_y;       // to the center of the closest neighbour
} cells_t;

// the centers of a cell and its neighbours
typedef struct {
    int ix, iy, nx, ny, seed;
    float jitter;
    float px[9], py[9];
    uint32_t hash[9];
} centers_t;

// they are the same for many pixels
static const centers_t* find_centers(int ix, int iy, int nx, int ny, float jitter, int seed) {
    enum { NUM = 16 };
    static centers_t cache[NUM];
    centers_t* c = &cache[seed % NUM];
    if (c->ix == ix && c->iy == iy && c->nx == nx && c->ny == ny && c->seed == seed && c->jitter == jitter) {
        return c;
    }
    *c = (centers_t){ .ix = ix, .iy = iy, .nx = nx, .ny = ny, .seed = seed, .jitter = jitter };
    for (int k = 0; k < 9; k++) {
        const int i = k % 3 - 1, j = k / 3 - 1;
        const int cx = ((ix + i) % nx + nx) % nx, cy = ((iy + j) % ny + ny) % ny;
        const uint32_t h = hash3(cx, cy, seed);
        c->px[k] = (float)(ix + i) + 0.5f + jitter * (hash_float(h) - 0.5f);
        c->py[k] = (float)(iy + j) + 0.5f + jitter * (hash_float(hash_u32(h)) - 0.5f);
        c->hash[k] = h;
    }
    return c;
}

// irregular cells: distance to the border, a random number for each cell, and the position in it
static cells_t cells(float u, float v, int nx, int ny, float jitter, int seed) {
    const float x = u * (float)nx, y = v * (float)ny;
    const centers_t* c = find_centers((int)floorf(x), (int)floorf(y), nx, ny, jitter, seed);
    float d1 = 1e12f, d2 = 1e12f;       // squared
    int best = 0, second = 0;
    for (int k = 0; k < 9; k++) {
        const float px = c->px[k], py = c->py[k];
        const float d = (px - x) * (px - x) + (py - y) * (py - y);
        if (d < d1) {
            d2 = d1;
            second = best;
            d1 = d;
            best = k;
        } else if (d < d2) {
            d2 = d;
            second = k;
        }
    }
    const float dist = sqrtf(d1);
    return (cells_t){
        .edge = sqrtf(d2) - dist, .id = hash_float(hash_u32(c->hash[best] + 77)), .dist = dist,
        .dx = x - c->px[best], .dy = y - c->py[best],
        .to_x = c->px[second] - c->px[best], .to_y = c->py[second] - c->py[best],
    };
}

// The furrows between the plates of old bark, x: distance to the furrow in meters, y: 1 for a vertical one and 0 for a
// horizontal one. The cells are much higher than wide, with 'edge' the horizontal furrows would be too wide.
static vec2_t bark_furrow(const cells_t* s, int nx, int ny) {
    const float x = s->to_x * (float)nx, y = s->to_y * (float)ny;
    const float len = sqrtf(s->to_x * s->to_x + s->to_y * s->to_y), scaled = fmaxf(sqrtf(x * x + y * y), 1e-3f);
    return vec2(0.5f * s->edge * len / scaled, fabsf(x) / scaled);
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
    vec3_t c = vm_lerp(rgb(0x1D2616), rgb(0x2F3E26), sat(blades * 0.8f + large * 0.5f));
    c = vm_lerp(c, rgb(0x3F4A2F), 0.50f * dry);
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

static texel_t tex_needles(float u, float v) {
    // several layers of single needles, each cell has one with a random direction
    const float a = tfbm(u, v, 4, 4, 240), b = tfbm(u, v, 32, 3, 245);
    texel_t t = { .color = vm_lerp(rgb(0x1C1612), rgb(0x2E241B), sat(0.5f + b)), .height = 0.10f * a, .ao = 0.45f };
    const int num = 7;
    for (int i = 0; i < num; i++) {
        const cells_t c = cells(u + 0.13f * (float)i, v + 0.29f * (float)i, 42, 42, 1.0f, 250 + i);
        const float angle = 57.0f * c.id, x = c.dx * cosf(angle) + c.dy * sinf(angle);
        // slightly bent
        const float y = c.dy * cosf(angle) - c.dx * sinf(angle) + 0.16f * x * x;
        const float needle = smooth(0.085f, 0.030f, fabsf(y)) * smooth(0.52f, 0.44f, fabsf(x));
        if (needle <= 0.0f) {
            continue;
        }
        // most are old and brown, a few are still green or already bleached
        const float hue = hash_float(hash2((int)(c.id * 65535.0f), i)), top = (float)(i + 1) / (float)num;
        vec3_t color = vm_lerp(rgb(0x45362A), rgb(0x775F46), hue);
        color = hue > 0.95f ? rgb(0x4A5230) : (hue < 0.05f ? rgb(0x9C8560) : color);
        t.color = vm_lerp(t.color, vm_mul(color, 0.45f + 0.60f * top), needle);
        t.height = mix(t.height, 0.10f * a + 0.11f * top, needle);
        t.ao = mix(t.ao, 0.50f + 0.50f * top, needle);
    }
    t.color = vm_mul(t.color, 1.0f + 0.5f * a);
    return t;
}

static texel_t tex_leaves(float u, float v) {
    // several layers of single leaves
    static const uint32_t tints[5] = { 0x7A5230, 0x6A4226, 0x86683A, 0x5A3C26, 0x745A3E };
    const float a = tfbm(u, v, 4, 4, 260), b = tfbm(u, v, 32, 3, 265);
    texel_t t = { .color = vm_lerp(rgb(0x1A1613), rgb(0x332A22), sat(0.5f + b)), .height = 0.10f * a, .ao = 0.45f };
    const int num = 6;
    for (int i = 0; i < num; i++) {
        const cells_t c = cells(u + 0.17f * (float)i, v + 0.31f * (float)i, 14, 14, 1.0f, 272 + i);
        const float angle = 57.0f * c.id, hue = hash_float(hash2((int)(c.id * 65535.0f), 20 + i));
        const float x = (c.dx * cosf(angle) + c.dy * sinf(angle)) / 0.50f, y = c.dy * cosf(angle) - c.dx * sinf(angle);
        const float side = fabsf(y) / 0.30f, leaf = smooth(0.0f, 0.12f, 1.0f - x * x - side);
        if (leaf <= 0.0f || hue < 0.35f) {
            continue;
        }
        const float top = (float)(i + 1) / (float)num, rib = smooth(0.10f, 0.02f, side);
        // less saturated, many of them are from the last years
        const vec3_t color = vm_lerp(rgb(tints[(int)(hue * 997.0f) % 5]), rgb(0x5A5046), 0.35f);
        t.color = vm_lerp(t.color, vm_mul(color, (0.50f + 0.50f * top) * (1.0f - 0.25f * rib + 0.4f * b)), leaf);
        t.height = mix(t.height, 0.10f * a + 0.14f * top + 0.05f * side, leaf);
        t.ao = mix(t.ao, 0.50f + 0.50f * top, leaf);
    }
    return t;
}

static texel_t tex_moss(float u, float v) {
    // Round cushions of different heights, made of small shoots. Seen from above, each of them is a star.
    const float a = tfbm(u, v, 4, 4, 280), b = tfbm(u, v, 32, 3, 285);
    const cells_t cushion = cells(u + 0.05f * a, v + 0.03f * b, 9, 9, 1.0f, 288);
    const float dome = smooth(0.0f, 0.55f, cushion.edge) * (0.55f + 0.45f * cushion.id);
    texel_t t = { .color = rgb(0x11180B), .height = 0.30f * dome + 0.12f * a, .ao = 0.40f };
    const int num = 4;
    for (int i = 0; i < num; i++) {
        const cells_t c = cells(u + 0.13f * (float)i, v + 0.29f * (float)i, 64, 64, 1.0f, 289 + i);
        const float angle = c.dist > 0.001f ? atan2f(c.dy, c.dx) + 57.0f * c.id : 0.0f;
        const float reach = 0.42f + 0.24f * cosf(6.0f * angle), shoot = smooth(reach, 0.55f * reach, c.dist);
        if (shoot <= 0.0f) {
            continue;
        }
        const float top = (float)(i + 1) / (float)num, tip = smooth(0.40f, 0.0f, c.dist);
        const vec3_t color = vm_lerp(rgb(0x253119), rgb(0x4F6433), sat(0.15f + 0.45f * tip + 0.35f * c.id + 0.6f * b));
        t.color = vm_lerp(t.color, vm_mul(color, 0.45f + 0.55f * top), shoot);
        t.height = mix(t.height, 0.30f * dome + 0.12f * a + 0.05f * top + 0.05f * tip, shoot);
        t.ao = mix(t.ao, 0.50f + 0.50f * top, shoot);
    }
    // it's dark between the cushions
    t.color = vm_mul(t.color, 0.40f + 0.60f * dome + 0.4f * a);
    t.ao *= 0.55f + 0.45f * dome;
    return t;
}

static texel_t tex_soil(float u, float v) {
    const float a = tfbm(u, v, 8, 5, 60), b = tfbm(u, v, 32, 3, 66);
    const cells_t clod = cells(u + 0.03f * a, v + 0.03f * b, 18, 18, 0.95f, 68);
    const float lump = smooth(0.0f, 0.5f, clod.edge) * (0.4f + 0.6f * clod.id);
    const vec3_t c = vm_lerp(rgb(0x2C2620), rgb(0x524940), sat(0.35f + 0.5f * lump + 0.6f * b));
    return (texel_t){ .color = c, .height = 0.32f * lump + 0.2f * a, .ao = 0.5f + 0.5f * lump };
}

static texel_t tex_road(float u, float v) {
    // packed earth, trampled by hooves and feet
    const float a = tfbm(u, v, 4, 5, 70), b = tfbm(u, v, 32, 4, 76);
    const cells_t step = cells(u + 0.03f * a, v + 0.02f * b, 9, 9, 1.0f, 83);
    const float hollow = step.id > 0.35f ? smooth(0.48f, 0.20f, step.dist + 0.25f * b) : 0.0f;
    // Only a few stones, which have nearly the color of the earth. Many pale ones look like confetti.
    const float bend = 0.13f * tnoise(u, v, 64, 79) + 0.07f * tnoise(u, v, 128, 80);
    const cells_t big = cells(u + 0.01f * a, v, 11, 11, 1.0f, 78), s = cells(u, v + 0.01f * a, 52, 52, 1.0f, 81);
    const float size = 0.10f + 1.2f * fmaxf(big.id - 0.84f, 0.0f);
    const float large = big.id > 0.84f ? smooth(size, size - 0.08f, big.dist + bend) : 0.0f;
    const float small = s.id > 0.72f ? smooth(0.36f, 0.20f, s.dist + bend) : 0.0f;
    vec3_t c = vm_lerp(rgb(0x352D24), rgb(0x5C5040), sat(0.5f + 0.7f * a + 0.6f * b - 0.25f * hollow));
    c = vm_mul(c, 1.0f + 0.22f * small * (2.0f * hash_float(hash2((int)(s.id * 9999.0f), 5)) - 0.6f));
    c = vm_lerp(c, vm_lerp(rgb(0x484139), rgb(0x625A4E), sat(0.5f + b)), 0.7f * large);
    const float stone = fmaxf(large, 0.5f * small);
    return (texel_t){
        .color = c, .height = 0.09f * stone + 0.14f * a + 0.07f * b - 0.09f * hollow, .ao = 0.95f - 0.15f * hollow,
    };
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
    // Gneiss and mica schist: calm slabs with thin layers along u, and a few joints which start and end somewhere. It's
    // dark, because the surface is old and full of lichen. The color is a neutral grey, rock.glsl has the tints.
    const float warp = tfbm(u, v, 4, 4, 80);
    const float bend = v + 0.035f * warp;
    const cells_t block = cells(u + 0.03f * warp, bend, 3, 7, 1.0f, 87);
    const cells_t chip = cells(u + 0.02f * warp, bend, 7, 26, 1.0f, 88);
    // most edges are only a change of the relief, an open joint everywhere looks like a wall made of stones
    const float open = smooth(-0.05f, 0.25f, tnoise(u, v, 4, 82) + 0.5f * tnoise(u, v, 16, 83));
    const float crack = 1.0f - open * (1.0f - smooth(0.0f, 0.045f, block.edge));
    const float split = 1.0f - open * (1.0f - smooth(0.0f, 0.14f, chip.edge));
    // the layers are long and thin, and only visible in some places
    const float wave = bend + 0.03f * tnoise(u, v, 4, 86) + 0.010f * tnoise(u, v, 16, 90);
    const float strata = 0.25f + 0.75f * smooth(-0.15f, 0.30f, tfbm(u, v, 4, 2, 92));
    const float thick = noise2_tiled(u * 7.0f, wave * 29.0f, 7, 29, 84);
    const float thin = noise2_tiled(u * 24.0f, wave * 96.0f, 24, 96, 85);
    const float layers = strata * (0.6f * thick + 0.8f * thin);
    const float fine = tfbm(u, v, 64, 3, 89);
    const float light = sat(0.34f + 0.26f * block.id + 0.16f * (chip.id - 0.5f) + 0.20f * layers + 0.6f * fine);
    vec3_t c = vm_lerp(rgb(0x1F1F1E), rgb(0x555350), light);
    const float lichen = smooth(0.22f, 0.40f, tfbm(u, v, 16, 4, 91));
    c = vm_lerp(c, rgb(0x6A6B62), 0.40f * lichen);
    const float moss = smooth(0.05f, 0.35f, tfbm(u, v, 4, 5, 93) + 0.25f * (1.0f - split));
    c = vm_lerp(c, rgb(0x272C18), 0.40f * moss);
    c = vm_mul(c, (0.45f + 0.55f * crack) * (0.75f + 0.25f * split));
    // each block has its own height, the step between two of them is a few pixels wide, otherwise it would be jagged
    const float slab = (facet(&block) - 0.5f) * smooth(0.0f, 0.05f, block.edge);
    const float flake = (facet(&chip) - 0.5f) * smooth(0.0f, 0.18f, chip.edge);
    return (texel_t){
        .color = c,
        .height = 0.5f + 0.60f * slab + 0.16f * flake - 0.12f * (1.0f - crack) + 0.07f * layers + 0.06f * fine,
        .ao = (0.55f + 0.45f * crack) * (0.80f + 0.20f * split),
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

typedef struct { float edge, id, dx, dy; } stone_t;

// Broken stones the way a mason puts them together: rough courses, with one thick stone or up to three thin ones on top
// of each other, some of them in two pieces. All distances are in meters.
static stone_t rubble(float u, float v, int courses, int seed) {
    // nothing is straight
    const float wu = u + 0.012f * tnoise(u, v, 8, seed) + 0.005f * tnoise(u, v, 32, seed + 1);
    const float wv = v + 0.014f * tnoise(u, v, 4, seed + 2) + 0.010f * tnoise(u, v, 16, seed + 3);
    const float y = wv * (float)courses;
    const int row = (((int)floorf(y)) % courses + courses) % courses;
    const uint32_t row_hash = hash2(row, seed);
    const int num = 5 + (int)(row_hash % 3);
    const float x = wu * (float)num + hash_float(hash_u32(row_hash));
    int col = (int)floorf(x);
    float b[2];
    // the joints between two stones are at irregular positions
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < 2; i++) {
            const int c = ((col + i) % num + num) % num;
            b[i] = (float)(col + i) + 0.7f * (hash_float(hash3(c, row, seed + 4)) - 0.5f);
        }
        col += pass > 0 ? 0 : (x < b[0] ? -1 : (x >= b[1] ? 1 : 0));
    }
    const float cell_w = (b[1] - b[0]) * MATERIAL_TILE / (float)num, cell_h = MATERIAL_TILE / (float)courses;
    uint32_t h = hash3((col % num + num) % num, row, seed + 5);
    const float kind = hash_float(h);
    const int layers = kind < 0.16f ? 1 : (kind < 0.72f ? 2 : 3);
    float t = sat((x - b[0]) / (b[1] - b[0])), fy = y - floorf(y), y0 = 0.0f, y1 = 1.0f;
    for (int i = 1; i < layers; i++) {
        h = hash_u32(h);
        const float tilt = 0.30f * (hash_float(hash_u32(h + 9)) - 0.5f) * (t - 0.5f);
        const float s = ((float)i + 0.45f * (hash_float(h) - 0.5f)) / (float)layers + tilt;
        if (fy >= s) {
            y0 = s;
            h += 77;
        } else {
            y1 = fminf(y1, s);
        }
    }
    float x0 = 0.0f, x1 = 1.0f;
    h = hash_u32(h + (uint32_t)(y0 > 0.0f) * 31 + (uint32_t)(y1 < 1.0f) * 57);
    if (layers > 1 && hash_float(h) < 0.55f) {
        const float s = 0.30f + 0.40f * hash_float(hash_u32(h + 1)) + 0.12f * (fy - 0.5f);
        x0 = t < s ? 0.0f : s;
        x1 = t < s ? s : 1.0f;
        h = hash_u32(h + (t < s ? 3 : 5));
    }
    const float hw = 0.5f * (x1 - x0) * cell_w, hh = 0.5f * (y1 - y0) * cell_h;
    const float dx = (t - 0.5f * (x0 + x1)) * cell_w, dy = (fy - 0.5f * (y0 + y1)) * cell_h;
    // a rectangle with broken corners
    const float r = fminf(hw, hh) * (0.35f + 0.45f * hash_float(hash_u32(h + 11)));
    const float qx = fabsf(dx) - hw + r, qy = fabsf(dy) - hh + r;
    const float out = sqrtf(fmaxf(qx, 0.0f) * fmaxf(qx, 0.0f) + fmaxf(qy, 0.0f) * fmaxf(qy, 0.0f));
    return (stone_t){
        .edge = r - out - fminf(fmaxf(qx, qy), 0.0f), .id = hash_float(hash_u32(h + 13)), .dx = dx / hw, .dy = dy / hh,
    };
}

// gneiss: gray, some stones are brown from the iron in it
static vec3_t gneiss(float u, float v, float id) {
    const float fine = tfbm(u, v, 32, 4, 125);
    const float layers = noise2_tiled(u * 8.0f, v * 64.0f, 8, 64, 126 + (int)(id * 20.0f));
    const float hue = hash_float(hash2((int)(id * 9999.0f), 3));
    const vec3_t c = vm_lerp(rgb(0x4E4C49), rgb(0x8C867C), sat(0.10f + 0.65f * id + 0.6f * fine + 0.15f * layers));
    return vm_lerp(c, rgb(0x6E5E4C), hue > 0.80f ? 0.45f : 0.10f * hue);
}

// how much a stone is tilted or curved
static float stone_shape(const stone_t* s) {
    const float a = 40.0f * s->id;
    return 0.35f * s->id + 0.25f * (cosf(a) * s->dx + sinf(a) * s->dy);
}

static texel_t tex_masonry(float u, float v) {
    // the joints are full of lime mortar, which also covers a part of the stones
    const stone_t s = rubble(u, v, 8, 1200);
    const float n = tfbm(u, v, 32, 4, 127), spots = tfbm(u, v, 4, 5, 128);
    const float cover = 0.012f + 0.045f * smooth(-0.05f, 0.45f, spots) + 0.020f * n;
    const float stone = smooth(cover - 0.006f, cover + 0.008f, s.edge);
    vec3_t mortar = vm_lerp(rgb(0x7C7466), rgb(0x9C9484), sat(0.5f + 0.9f * n + 0.5f * spots));
    mortar = vm_mul(mortar, 1.0f - 0.10f * smooth(0.012f, 0.0f, fabsf(s.edge - cover)));
    vec3_t c = vm_lerp(mortar, gneiss(u, v, s.id), stone);
    c = vm_mul(c, 0.92f + 0.35f * tfbm(u, v, 2, 3, 129));
    return (texel_t){
        .color = c, .height = 0.05f * n + stone * (0.05f + 0.10f * stone_shape(&s)), .ao = 0.85f + 0.15f * stone,
    };
}

// Stones from the fields: no courses, no right angles. 'edge' is 0 at the border and about 1 in the middle.
static cells_t field_stones(float u, float v, int nx, int ny, int seed) {
    const float wu = u + 0.020f * tnoise(u, v, 8, seed) + 0.008f * tnoise(u, v, 32, seed + 1);
    const float wv = v + 0.016f * tnoise(u, v, 8, seed + 2) + 0.007f * tnoise(u, v, 32, seed + 3);
    cells_t s = cells(wu, wv, nx, ny, 1.0f, seed + 4);
    // round corners, and stones which don't fill their place
    s.edge = fminf(s.edge, 1.25f * (0.72f + 0.25f * s.id - s.dist));
    return s;
}

static texel_t tex_drystone(float u, float v) {
    // without mortar: open gaps with smaller stones in them, moss and lichen
    const float n = tfbm(u, v, 32, 4, 137);
    const cells_t big = field_stones(u, v, 6, 11, 1300), small = field_stones(u, v, 17, 27, 1310);
    const float front = smooth(0.030f, 0.075f, big.edge + 0.04f * n), behind = smooth(0.05f, 0.16f, small.edge);
    const float round = sqrtf(sat(2.2f * big.edge)), id = front > 0.5f ? big.id : small.id;
    vec3_t c = vm_mul(gneiss(u, v, id), front > 0.5f ? 0.70f + 0.30f * round : 0.62f);
    c = vm_lerp(c, rgb(0x8F9184), 0.55f * smooth(0.16f, 0.34f, tfbm(u, v, 16, 4, 141)));
    c = vm_lerp(c, rgb(0x343B1C), 0.75f * smooth(0.10f, 0.35f, tfbm(u, v, 4, 5, 142) + 0.15f * (1.0f - round)));
    const float stone = fmaxf(front, 0.75f * behind);
    c = vm_lerp(rgb(0x25221D), c, stone);
    return (texel_t){
        .color = c,
        .height = front * (0.16f + 0.24f * round + 0.10f * facet(&big) + 0.07f * n) + (1.0f - front) * 0.08f * behind,
        .ao = 0.40f + 0.60f * stone * (0.65f + 0.35f * fmaxf(front, 0.3f) * round),
    };
}

// The surface of one stone, broken along its layers. For stones with their own mesh, it's used with twice the size.
static texel_t tex_gneiss(float u, float v) {
    const float warp = tfbm(u, v, 4, 4, 160), n = tfbm(u, v, 64, 3, 161), a = tfbm(u, v, 8, 5, 164);
    const float bend = v + 0.05f * warp;
    const float layers = noise2_tiled(u * 4.0f, bend * 32.0f, 4, 32, 168)
        + 0.6f * noise2_tiled(u * 16.0f, bend * 128.0f, 16, 128, 169);
    // small steps where a piece has split off
    const cells_t chip = cells(u + 0.04f * a, bend + 0.03f * n, 5, 11, 1.0f, 170);
    const float edge = smooth(0.0f, 0.08f, chip.edge);
    vec3_t c = vm_lerp(rgb(0x4C4A47), rgb(0x8E887E), sat(0.42f + 0.22f * layers + 0.5f * a + 0.8f * n));
    c = vm_lerp(c, rgb(0x6E5E4C), 0.5f * smooth(0.10f, 0.40f, tfbm(u, v, 4, 4, 171)));
    // quartz and mica
    c = vm_lerp(c, rgb(0xB4AFA4), 0.55f * smooth(0.34f, 0.60f, tnoise(u, v, 128, 172)));
    c = vm_lerp(c, rgb(0x2A2826), 0.55f * smooth(0.34f, 0.60f, tnoise(u, v, 128, 173)));
    const float lichen = smooth(0.17f, 0.24f, tfbm(u, v, 16, 5, 174));
    c = vm_lerp(c, vm_lerp(rgb(0x8F9184), rgb(0x7E8266), sat(0.5f + 3.0f * a)), 0.6f * lichen);
    c = vm_lerp(c, rgb(0x343B1C), 0.65f * smooth(0.18f, 0.40f, tfbm(u, v, 4, 5, 175)));
    c = vm_mul(c, 0.72f + 0.28f * edge);
    return (texel_t){
        .color = c, .height = 0.13f * facet(&chip) + 0.05f * layers + 0.10f * a + 0.05f * n + 0.03f * lichen,
        .ao = 0.70f + 0.30f * edge,
    };
}

// Matted straws in all directions. They are at most as long as a grid cell, so four cells are enough.
#define STRAW_LAYERS (10)
#define STRAW_CELLS (17)            // at most, in both directions
typedef struct { float id, x, y, dx, dy, len, width; } straw_t;

static int straw_num(int layer) {
    return 11 + 3 * (layer % 3);
}

static const straw_t* find_straws(int layer) {
    static straw_t straws[STRAW_LAYERS][STRAW_CELLS * STRAW_CELLS];
    if (straws[layer][0].len == 0.0f) {
        const int num = straw_num(layer);
        for (int i = 0; i < num * num; i++) {
            const uint32_t h = hash2(i % num + 64 * (i / num), 1820 + layer);
            const float id = hash_float(h), a = 6.28f * hash_float(hash_u32(h + 1));
            straws[layer][i] = (straw_t){
                .id = id, .x = hash_float(hash_u32(h + 3)), .y = hash_float(hash_u32(h + 4)),
                .dx = cosf(a), .dy = sinf(a),
                .len = 0.24f + 0.16f * hash_float(hash_u32(h + 2)), .width = 0.030f + 0.025f * id,
            };
        }
    }
    return straws[layer];
}

static texel_t tex_dung(float u, float v) {
    const float n = tfbm(u, v, 32, 4, 180), old = tfbm(u, v, 4, 4, 181);
    texel_t t = {
        .color = vm_lerp(rgb(0x1E1712), rgb(0x3E2F22), sat(0.5f + 1.2f * n + 0.6f * old)),
        .height = 0.10f * n, .ao = 0.62f,
    };
    for (int k = 0; k < STRAW_LAYERS; k++) {
        const straw_t* straws = find_straws(k);
        const int num = straw_num(k);
        // each layer is moved, else the grid would be visible
        const float x = u * (float)num + hash_float(hash2(k, 182)), y = v * (float)num + hash_float(hash2(k, 183));
        const int cx = (int)floorf(x - 0.5f), cy = (int)floorf(y - 0.5f);
        const float up = (float)(k + 1) / (float)STRAW_LAYERS;
        for (int i = 0; i < 4; i++) {
            const int gx = cx + (i & 1), gy = cy + (i >> 1);
            const straw_t* s = &straws[((gy + num) % num) * num + (gx + num) % num];
            const float px = x - (float)gx - 0.43f - 0.14f * s->x, py = y - (float)gy - 0.43f - 0.14f * s->y;
            const float along = px * s->dx + py * s->dy;
            const float across = fabsf(py * s->dx - px * s->dy + 0.25f * along * along);
            if (fabsf(along) < s->len && across < s->width) {
                const float round = 1.0f - 0.7f * across / s->width;
                const float light = sat(s->id * s->id + 0.5f * old + 0.25f * up - 0.1f);
                const vec3_t c = vm_lerp(rgb(0x3A2B1D), rgb(0x92815C), light);
                t = (texel_t){
                    .color = vm_mul(c, 0.6f + 0.4f * round), .height = 0.05f * up + 0.03f * round + 0.10f * n,
                    .ao = 0.70f + 0.30f * up,
                };
            }
        }
    }
    return t;
}

static texel_t tex_plaster(float u, float v) {
    const float a = tfbm(u, v, 2, 5, 130), b = tfbm(u, v, 32, 3, 136);
    vec3_t c = vm_lerp(rgb(0xAFA38E), rgb(0xCFC6B4), sat(0.6f + 0.8f * a + 0.2f * b));
    c = vm_lerp(c, rgb(0x9B8560), 0.45f * smooth(0.22f, 0.5f, tfbm(u, v, 8, 4, 139)));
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
    vec3_t c = wood(u + id, v, id, 0x3A2F25, 0x7C6A55);
    c = vm_lerp(rgb(0x6E6046), c, smooth(0.15f, 0.45f, round));
    c = vm_mul(c, 0.45f + 0.55f * round);
    return (texel_t){ .color = c, .height = 0.75f * round, .ao = 0.4f + 0.6f * round };
}

static texel_t tex_firewood(float u, float v) {
    const cells_t s = cells(u + 0.006f * tnoise(u, v, 16, 190), v, 16, 18, 0.80f, 191);
    // it's dark between the logs
    const float log = smooth(0.11f, 0.29f, s.edge), n = tfbm(u, v, 32, 3, 192);
    const vec3_t c = vm_lerp(rgb(0x5A4638), rgb(0xA0866C), sat(0.15f + 0.8f * s.id + 0.5f * n));
    return (texel_t){
        .color = vm_lerp(rgb(0x0E0C0A), c, log), .height = 0.5f * log + 0.05f * n, .ao = 0.3f + 0.7f * log,
    };
}

static texel_t tex_framework(float u, float v) {
    // two bays with posts and one rail, and a long brace in every other one. The same as framework() in
    // building_parts.c, which replaces it at a small distance.
    const float wx = u + 0.004f * tnoise(u, v, 8, 160), wy = v + 0.004f * tnoise(u, v, 8, 161);
    const float bx = wx * 2.0f - floorf(wx * 2.0f), post = 0.5f * fminf(bx, 1.0f - bx);
    const float rail = fminf(fabsf(wy - 0.36f), fminf(wy, 1.0f - wy) + 0.004f);
    const float brace = wx < 0.5f ? fabsf(bx - 1.15f * wy) * 0.33f : 1.0f;
    const float d = fminf(fminf(post, rail), brace), beam = smooth(0.040f, 0.034f, d);
    const texel_t wall = tex_plaster(u, v);
    const bool vertical = post < rail;
    const vec3_t oak = wood(vertical ? v : u, vertical ? u : v, 0.3f, 0x35291F, 0x67523F);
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

// Long ridges which split and join again, with narrow and deep furrows between them. They are light grey, rough and
// broken by many small cracks.
static texel_t tex_oak(float u, float v) {
    enum { NX = 19, NY = 4, PIECES_X = 26, PIECES_Y = 21 };
    const float n = tfbm(u, v, 32, 4, 222), bend = 0.035f * tfbm(u, v, 4, 3, 220), rough = tfbm(u, v, 16, 4, 225);
    const float x = u + bend + 0.012f * rough;
    const cells_t s = cells(x, v + 3.0f * bend + 0.06f * rough, NX, NY, 1.0f, 221);
    const vec2_t furrow = bark_furrow(&s, NX, NY);
    // where one ridge ends above another one, there's only a crack
    const float deep = smooth(0.25f, 0.85f, furrow.y), width = 0.0015f + 0.007f * tfbm(u, v, 8, 2, 227);
    const float side = smooth(width, width + 0.011f, furrow.x + 0.007f * n);
    const float ridge = mix(mix(0.70f, 0.0f, deep), 1.0f, side);
    const cells_t piece = cells(x + 0.010f * n, v + 0.030f * n, PIECES_X, PIECES_Y, 1.0f, 228);
    const vec2_t gap = bark_furrow(&piece, PIECES_X, PIECES_Y);
    const float crack = smooth(0.0045f, 0.0010f, gap.x + 0.004f * n) * smooth(0.95f, 0.60f, gap.y);
    vec3_t c = vm_lerp(rgb(0x5C564D), rgb(0x8C867A), sat(0.45f + 0.40f * (piece.id - 0.5f) + 1.3f * n));
    c = vm_lerp(c, rgb(0x767A60), 0.40f * smooth(0.05f, 0.35f, tfbm(u, v, 4, 4, 223)));
    c = vm_mul(c, 1.0f - 0.45f * crack);
    c = vm_lerp(rgb(0x29231E), c, ridge);
    return (texel_t){
        .color = c,
        .height = 0.55f * ridge + ridge * (0.10f * piece.id - 0.10f * crack) + 0.22f * n,
        .ao = 0.45f + 0.55f * ridge,
    };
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

// Long plates with deep furrows between them, covered with thin scales. The color is multiplied with orange in the
// upper part of the tree.
static texel_t tex_pine(float u, float v) {
    enum { NX = 8, NY = 3 };
    const float n = tfbm(u, v, 32, 4, 243), bend = 0.05f * tfbm(u, v, 4, 3, 240);
    const float rough = 0.05f * tfbm(u, v, 16, 3, 246);
    const cells_t large = cells(u + bend + 0.4f * rough, v + 2.0f * bend + rough, NX, NY, 1.0f, 241);
    const cells_t small = cells(u - bend + 0.5f * rough, v + rough, 17, 10, 1.0f, 244);
    // the furrows have different widths, and some of them end between two plates
    const float width = 0.004f + 0.022f * tfbm(u, v, 4, 2, 248);
    const float plate = smooth(width, width + 0.011f, bark_furrow(&large, NX, NY).x + 0.012f * n);
    const float scale = smooth(0.0f, 0.10f, small.edge + 0.25f * n);
    // reddish where a scale has fallen off
    const float gone = small.id > 0.72f ? scale : 0.0f;
    vec3_t c = vm_lerp(rgb(0x574C44), rgb(0x7E7266), sat(0.45f + 0.7f * (small.id - 0.4f) + 1.2f * n));
    c = vm_lerp(c, rgb(0x6E5645), 0.60f * gone);
    c = vm_mul(c, 0.80f + 0.20f * scale);
    c = vm_lerp(vm_lerp(rgb(0x2E2621), rgb(0x43362D), sat(0.5f + 2.0f * n)), c, plate);
    return (texel_t){
        .color = c,
        .height = 0.38f * plate + plate * (0.05f * scale + 0.07f * small.id - 0.05f * gone) + 0.12f * n,
        .ao = 0.50f + 0.50f * plate,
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
    [MATERIAL_PEBBLES] = tex_pebbles,   [MATERIAL_DRYSTONE] = tex_drystone,
    [MATERIAL_GNEISS] = tex_gneiss,
    [MATERIAL_DUNG] = tex_dung,         [MATERIAL_FIREWOOD] = tex_firewood,
    [MATERIAL_NEEDLES] = tex_needles,   [MATERIAL_LEAVES] = tex_leaves,
    [MATERIAL_MOSS] = tex_moss,
};

static size_t mip_offset(int mip) {
    size_t res = 0;
    for (int i = 0; i < mip; i++) {
        res += (LAYER_SIZE >> (2 * i)) * NUM_MATERIALS;
    }
    return res;
}

static uint8_t* layer_ptr(uint8_t* base, int mip, int layer) {
    return base + mip_offset(mip) + (size_t)layer * (LAYER_SIZE >> (2 * mip));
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

static void generate(material_t material) {
    texel_t* texels = state.texels;
    float lo = 1e6f, hi = -1e6f;
    for (int x = 0; x < SIZE; x++) {
        pixel.u[x] = ((float)x + 0.5f) / SIZE;
    }
    for (int y = 0; y < SIZE; y++) {
        pixel.v = ((float)y + 0.5f) / SIZE;
        for (int x = 0; x < SIZE; x++) {
            pixel.x = x;
            const texel_t t = funcs[material](pixel.u[x], pixel.v);
            texels[y * SIZE + x] = t;
            lo = fminf(lo, t.height);
            hi = fmaxf(hi, t.height);
        }
    }
    uint8_t* color = layer_ptr(state.color.data, 0, material);
    uint8_t* normal = layer_ptr(state.normal.data, 0, material);
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            const texel_t* t = &texels[y * SIZE + x];
            const float hx =
                texels[y * SIZE + ((x + 1) & (SIZE - 1))].height - texels[y * SIZE + ((x - 1) & (SIZE - 1))].height;
            const float hy =
                texels[((y + 1) & (SIZE - 1)) * SIZE + x].height - texels[((y - 1) & (SIZE - 1)) * SIZE + x].height;
            const vec3_t n = vm_normalize(vec3(-hx * 9.0f, -hy * 9.0f, 1.0f));
            uint8_t* c = &color[(y * SIZE + x) * 4];
            c[0] = linear_to_srgb8(t->color.x);
            c[1] = linear_to_srgb8(t->color.y);
            c[2] = linear_to_srgb8(t->color.z);
            c[3] = to_u8((t->height - lo) / (hi - lo));
            uint8_t* o = &normal[(y * SIZE + x) * 4];
            o[0] = to_u8(0.5f + 0.5f * n.x);
            o[1] = to_u8(0.5f + 0.5f * n.y);
            o[2] = to_u8(t->ao);
            o[3] = 255;
        }
    }
    downsample(state.color.data, material);
    downsample(state.normal.data, material);
}

static void init_pixels(pixels_t* p) {
    const size_t size = mip_offset(NUM_MIPS);
    *p = (pixels_t){
        .width = SIZE, .height = SIZE, .num_layers = NUM_MATERIALS, .num_mips = NUM_MIPS,
        .data = malloc(size), .size = size,
    };
}

void materials_paint(material_t material) {
    if (!state.color.data) {
        init_pixels(&state.color);
        init_pixels(&state.normal);
        state.texels = malloc(SIZE * SIZE * sizeof(texel_t));
    }
    generate(material);
}

const char* materials_name(material_t material) {
    static const char* names[NUM_MATERIALS] = {
        [MATERIAL_GRASS] = "grass", [MATERIAL_FOREST] = "forest floor", [MATERIAL_SOIL] = "soil",
        [MATERIAL_ROAD] = "road", [MATERIAL_ROCK] = "rock", [MATERIAL_STRAW] = "straw",
        [MATERIAL_COBBLE] = "cobblestones", [MATERIAL_MASONRY] = "masonry", [MATERIAL_PLASTER] = "plaster",
        [MATERIAL_PLANKS] = "planks", [MATERIAL_LOGS] = "logs", [MATERIAL_FRAMEWORK] = "half-timbered wall",
        [MATERIAL_SHINGLES] = "shingles", [MATERIAL_THATCH] = "thatch", [MATERIAL_SPRUCE] = "bark of a spruce",
        [MATERIAL_BEECH] = "bark of a beech", [MATERIAL_FIR] = "bark of a fir", [MATERIAL_OAK] = "bark of an oak",
        [MATERIAL_BIRCH] = "bark of a birch", [MATERIAL_PINE] = "bark of a pine",
        [MATERIAL_MAPLE] = "bark of a maple", [MATERIAL_ASPEN] = "bark of an aspen",
        [MATERIAL_PEBBLES] = "pebbles", [MATERIAL_DRYSTONE] = "dry stone wall", [MATERIAL_GNEISS] = "stone",
        [MATERIAL_DUNG] = "dung", [MATERIAL_FIREWOOD] = "firewood",
        [MATERIAL_NEEDLES] = "needles", [MATERIAL_LEAVES] = "leaves", [MATERIAL_MOSS] = "moss",
    };
    return names[material];
}

const pixels_t* materials_color(void) {
    return &state.color;
}

const pixels_t* materials_normal(void) {
    return &state.normal;
}

void materials_free(void) {
    free(state.color.data);
    free(state.normal.data);
    free(state.texels);
    state.color = state.normal = (pixels_t){ 0 };
    state.texels = 0;
}
