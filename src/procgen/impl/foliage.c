// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include "procgen/foliage.h"
#include "base/noise.h"
#include "base/rng.h"

#define CELL (512)
#define WIDTH (FOLIAGE_COLUMNS * CELL)
#define HEIGHT (FOLIAGE_ROWS * CELL)
#define NUM_MIPS (8)                // the last one has 4 pixels per cell
#define BORDER (4.0f / CELL)

// 'nx' and 'ny' are the direction of the surface, 'ao' is lower for leaves which are covered by others
typedef struct { float r, g, b, a, nx, ny, ao; } pixel_t;
#define NUM_CHANNELS (7)
static_assert(sizeof(pixel_t) == NUM_CHANNELS * sizeof(float), "pixel_t is also used as an array");

static struct {
    pixels_t color, normal;
    foliage_shape_t shapes[NUM_FOLIAGE_CELLS];
} state;

// the cell which is currently painted
static pixel_t* canvas;
static rng_t rng;
// used for everything which is painted
static struct { vec2_t tilt; float ao; } brush;

static float rnd(float lo, float hi) {
    return rng_range(&rng, lo, hi);
}

// a new direction for the next leaf
static void tilt_brush(float amount) {
    brush.tilt = vec2(rnd(-amount, amount), rnd(-amount, amount));
}

static void put(int x, int y, vec3_t color, vec2_t normal, float coverage) {
    pixel_t* p = &canvas[y * CELL + x];
    p->r = mix(p->r, color.x, coverage);
    p->g = mix(p->g, color.y, coverage);
    p->b = mix(p->b, color.z, coverage);
    p->a = p->a + (1.0f - p->a) * coverage;
    p->nx = mix(p->nx, normal.x, coverage);
    p->ny = mix(p->ny, normal.y, coverage);
    p->ao = mix(p->ao, brush.ao, coverage);
}

// a line which gets thinner, coordinates are 0 to 1
static void stroke(vec2_t a, vec2_t b, float ra, float rb, vec3_t ca, vec3_t cb) {
    const float r = fmaxf(ra, rb) + 1.5f / CELL;
    const int x0 = clampi((int)((fminf(a.x, b.x) - r) * CELL), 1, CELL - 2),
              x1 = clampi((int)((fmaxf(a.x, b.x) + r) * CELL), 1, CELL - 2);
    const int y0 = clampi((int)((fminf(a.y, b.y) - r) * CELL), 0, CELL - 2),
              y1 = clampi((int)((fmaxf(a.y, b.y) + r) * CELL), 0, CELL - 2);
    const float dx = b.x - a.x, dy = b.y - a.y, inv = 1.0f / fmaxf(dx * dx + dy * dy, 1e-8f);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const float px = ((float)x + 0.5f) / CELL - a.x, py = ((float)y + 0.5f) / CELL - a.y;
            const float t = sat((px * dx + py * dy) * inv);
            const float ex = px - t * dx, ey = py - t * dy;
            const float d = sqrtf(ex * ex + ey * ey) - mix(ra, rb, t);
            const float cov = sat(0.5f - d * CELL);
            if (cov > 0.0f) {
                // round, like a cylinder
                const float k = 0.7f / fmaxf(mix(ra, rb, t), 1.0f / CELL);
                put(x, y, vm_lerp(ca, cb, t), vec2(brush.tilt.x + k * ex, brush.tilt.y + k * ey), cov);
            }
        }
    }
}

typedef enum { LEAF_OVAL, LEAF_OAK, LEAF_HEART, LEAF_MAPLE, NUM_LEAF_SHAPES } leaf_shape_t;

static float exact_leaf_width(leaf_shape_t shape, float t) {
    switch (shape) {
        case LEAF_OAK: return powf(sinf(VECMATH_PI * powf(t, 1.35f)), 0.7f) * (0.72f + 0.28f * cosf(t * 24.0f));
        case LEAF_HEART: return powf(sinf(VECMATH_PI * powf(t, 0.55f)), 0.8f) * mix(1.1f, 0.85f, t);
        default: return powf(sinf(VECMATH_PI * powf(t, 0.85f)), 0.85f);
    }
}

// for each pixel of a leaf
static float leaf_width(leaf_shape_t shape, float t) {
    enum { NUM = 4096 };
    static float table[NUM_LEAF_SHAPES][NUM + 1];
    if (table[shape][NUM / 2] == 0.0f) {
        for (int i = 1; i < NUM; i++) {
            table[shape][i] = exact_leaf_width(shape, (float)i / (float)NUM);
        }
    }
    const float x = t * (float)NUM;
    const int i = (int)x;
    return mix(table[shape][i], table[shape][i + 1], x - (float)i);
}

#define WIDEST_LEAF (1.12f)         // more than the highest result of leaf_width()

static void leaf(vec2_t pos, float angle, float len, float width, leaf_shape_t shape, vec3_t color) {
    const float c = cosf(angle), s = sinf(angle);
    const int x0 = clampi((int)((pos.x - len) * CELL), 1, CELL - 2),
              x1 = clampi((int)((pos.x + len) * CELL), 1, CELL - 2);
    const int y0 = clampi((int)((pos.y - len) * CELL), 0, CELL - 2),
              y1 = clampi((int)((pos.y + len) * CELL), 0, CELL - 2);
    const float light = rnd(0.72f, 1.2f);
    const float border = 5.0f / CELL;
    tilt_brush(0.55f);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const float px = ((float)x + 0.5f) / CELL - pos.x, py = ((float)y + 0.5f) / CELL - pos.y;
            const float t = (px * c + py * s) / len, v = -px * s + py * c;
            // most pixels are too far away from the leaf to change anything
            if (t <= 0.0f || t >= 1.0f || fabsf(v) > 0.5f * width * WIDEST_LEAF + border) {
                continue;
            }
            const float w = 0.5f * width * leaf_width(shape, t);
            const float cov = sat((w - fabsf(v)) * CELL + 0.5f);
            if (cov <= 0.0f) {
                // the leaves below are darker around this one
                pixel_t* p = &canvas[y * CELL + x];
                p->ao = fmaxf(p->ao * mix(0.72f, 1.0f, sat((fabsf(v) - w) / border)), fminf(p->ao, 0.25f));
                continue;
            }
            // middle rib, side ribs, and one half is brighter than the other
            const float rib = smooth(1.4f / CELL, 0.3f / CELL, fabsf(v));
            const float side = 0.5f + 0.5f * cosf((t * 9.0f - fabsf(v) / width * 3.0f) * 2.0f * VECMATH_PI);
            const float shade = light * (v > 0.0f ? 1.08f : 0.9f) * (0.92f + 0.10f * side) + 0.25f * rib;
            // both halves are folded up, and the end hangs down
            const float fold = v > 0.0f ? -0.30f : 0.30f, hang = 0.7f * (t - 0.4f);
            const vec2_t n = vec2(brush.tilt.x + hang * c - fold * s, brush.tilt.y + hang * s + fold * c);
            put(x, y, vm_mul(color, shade), n, cov);
        }
    }
}

static vec2_t polar(vec2_t p, float angle, float r) {
    return vec2(p.x + r * cosf(angle), p.y + r * sinf(angle));
}

static vec3_t vary(uint32_t a, uint32_t b) {
    return vm_lerp(srgb_to_linear(a), srgb_to_linear(b), rnd(0.0f, 1.0f));
}

#define UP (0.5f * VECMATH_PI)

//=== cells ====================================================================
static void needles(vec2_t a, vec2_t b, float len, float spread, int num, vec3_t dark, vec3_t light) {
    const float dir = atan2f(b.y - a.y, b.x - a.x);
    for (int i = 0; i < num; i++) {
        const float t = step01(i, num);
        const vec2_t p = vm_lerp(a, b, t);
        const float l = len * (1.0f - 0.35f * t) * rnd(0.75f, 1.2f);
        const float side = (i & 1) ? 1.0f : -1.0f;
        // the end of a twig is younger and brighter
        const vec3_t c = vm_lerp(dark, light, sat(0.75f * t + rnd(-0.25f, 0.35f)));
        // needles point away from the twig on both sides
        const float out = 0.45f * side;
        brush.tilt = vec2(rnd(-0.35f, 0.35f) - out * sinf(dir), rnd(-0.35f, 0.35f) + out * cosf(dir));
        stroke(p, polar(p, dir + side * rnd(0.5f, 1.0f) * spread, l), 0.0021f, 0.0010f, vm_mul(c, 0.65f), c);
    }
}

// a side branch with twigs on both sides, 'spread' is the angle of the twigs
static void conifer_branch(vec2_t p, float angle, float len, float spread, vec3_t dark, vec3_t light) {
    const vec3_t wood = srgb_to_linear(0x3E3024);
    const vec2_t q = polar(p, angle, len);
    stroke(p, q, 0.0035f, 0.0012f, wood, wood);
    const int subs = 3 + (int)(len * 44.0f);
    for (int k = 0; k < subs; k++) {
        const float u = ((float)k + rnd(0.2f, 0.8f)) / (float)subs;
        const float l = (0.030f + 0.30f * len * powf(1.0f - u, 0.8f)) * rnd(0.6f, 1.15f);
        const vec2_t r = vm_lerp(p, q, u);
        const float side = (k & 1) ? 1.0f : -1.0f;
        // twigs in the back are darker
        const float shade = rnd(0.55f, 1.1f);
        brush.ao = mix(0.35f, 1.0f, sat((shade - 0.55f) / 0.4f)) * mix(0.55f, 1.0f, u);
        needles(
            r, polar(r, angle + side * spread * rnd(0.75f, 1.2f), l), 0.0125f, 0.95f, 8 + (int)(l * 420.0f),
            vm_mul(dark, shade), vm_mul(light, shade)
        );
    }
    brush.ao = 1.0f;
    needles(p, q, 0.0135f, 0.95f, 10 + (int)(len * 420.0f), dark, light);
}

static void paint_conifer(bool fir) {
    const vec3_t dark = srgb_to_linear(fir ? 0x172019 : 0x171E15), light = srgb_to_linear(fir ? 0x2E3A2E : 0x313B26);
    const vec3_t wood = srgb_to_linear(0x3E3024);
    const vec2_t root = vec2(0.5f, 0.0f), tip = vec2(0.5f, 0.95f);
    stroke(root, tip, 0.008f, 0.002f, wood, wood);
    const int num = fir ? 20 : 18;
    for (int i = 0; i < num; i++) {
        const float t = step01(i, num);
        // there are nearly no needles close to the trunk
        const float shape = powf(1.0f - 0.90f * t, 0.75f) * smooth(-0.30f, 0.22f, t);
        for (int side = -1; side <= 1; side += 2) {
            const float len = 0.49f * shape * rnd(0.62f, 1.04f);
            const vec2_t p = vm_lerp(root, tip, sat(t * 0.95f + rnd(0.0f, 0.03f)));
            const float angle = UP - (float)side * (fir ? 1.10f : 0.92f) * rnd(0.86f, 1.12f);
            conifer_branch(p, angle, len, fir ? 0.85f : 0.65f, dark, light);
        }
    }
    needles(root, tip, 0.015f, 0.9f, 300, dark, light);
}

typedef struct {
    leaf_shape_t shape;
    float len, aspect;
    float gap;              // between two leaves on a twig
    uint32_t dark, light;
} leaves_t;

// leaves alternate on both sides of a twig, 'depth' is 0 in the back and 1 in the front
static void leafy_twig(vec2_t p, float angle, float len, float depth, const leaves_t* l) {
    const vec3_t wood = srgb_to_linear(0x40352A);
    const float bend = rnd(-0.5f, 0.5f);
    const int num = 2 + (int)(len / l->gap);
    brush.ao = mix(0.45f, 1.0f, depth);
    stroke(p, polar(p, angle, 0.4f * len), 0.0028f, 0.0018f, wood, wood);
    for (int i = 0; i < num; i++) {
        const float side = i == num - 1 ? 0.0f : ((i & 1) ? 1.0f : -1.0f);
        const vec3_t c = vm_mul(vary(l->dark, l->light), mix(0.55f, 1.05f, depth) * rnd(0.75f, 1.2f));
        // seen from the side, leaves are narrow
        const float size = l->len * rnd(0.70f, 1.12f), turned = rnd(0.45f, 1.0f);
        const float dir = angle + side * rnd(0.6f, 1.15f);
        if (l->shape == LEAF_MAPLE) {
            // five lobes like the fingers of a hand
            for (int k = -2; k <= 2; k++) {
                const float lobe = size * (1.0f - 0.17f * (float)abs(k));
                leaf(p, dir + 0.62f * turned * (float)k, lobe, 0.42f * lobe, LEAF_OVAL, c);
            }
        } else {
            leaf(p, dir, size, size * l->aspect * turned, l->shape, c);
        }
        p = polar(p, angle, len / (float)num);
        angle += bend / (float)num + rnd(-0.07f, 0.07f);
    }
}

// the end of a branch with twigs in a plane, like the ones of a beech
static void paint_leaves(const leaves_t* l) {
    const vec3_t wood = srgb_to_linear(0x40352A);
    vec2_t axis[13];
    axis[0] = vec2(0.5f, 0.0f);
    for (int i = 1; i < 13; i++) {
        axis[i] = polar(axis[i - 1], UP + rnd(-0.28f, 0.28f), 0.072f);
        stroke(axis[i - 1], axis[i], 0.0075f - 0.0005f * (float)i, 0.007f - 0.0005f * (float)i, wood, wood);
    }
    static const int num_twigs[2] = { 13, 15 };
    for (int layer = 0; layer < 2; layer++) {
        const int num = num_twigs[layer];
        for (int i = 0; i < num; i++) {
            const float t = ((float)i + rnd(0.0f, 1.0f)) / (float)num;
            const vec2_t p = axis[clampi((int)(t * 12.99f), 1, 12)];
            const float side = ((i + layer) & 1) ? 1.0f : -1.0f;
            const float len = 0.50f * powf(sat(1.04f - t), 0.38f) * rnd(0.45f, 1.0f);
            const float angle = UP - side * mix(1.30f, 0.45f, t) * rnd(0.65f, 1.2f);
            leafy_twig(p, angle, len, (float)layer, l);
            // twigs of twigs
            for (int k = 0; k < 2 && len > 0.2f; k++) {
                const float turn = ((k & 1) ? 1.0f : -1.0f) * rnd(0.5f, 0.9f);
                const vec2_t q = polar(p, angle, len * rnd(0.25f, 0.8f));
                leafy_twig(q, angle + turn, len * rnd(0.3f, 0.5f), (float)layer, l);
            }
        }
    }
}

// needles in bunches at the ends of the twigs
static void paint_pine(void) {
    const vec3_t wood = srgb_to_linear(0x4F3E31), dark = srgb_to_linear(0x1C261D), light = srgb_to_linear(0x45533E);
    for (int i = 0; i < 30; i++) {
        const float t = step01(i, 30), side = (i & 1) ? 1.0f : -1.0f;
        const vec2_t p = vec2(0.5f, 0.05f + 0.62f * t);
        const float angle = UP - side * mix(1.25f, 0.15f, t) * rnd(0.6f, 1.2f), len = mix(0.36f, 0.22f, t);
        const vec2_t q = polar(p, angle, len * rnd(0.55f, 1.05f));
        const float shade = rnd(0.55f, 1.1f);
        stroke(vec2(0.5f, 0.0f), p, 0.008f, 0.004f, wood, wood);
        stroke(p, q, 0.004f, 0.002f, wood, wood);
        brush.ao = mix(0.4f, 1.0f, sat((shade - 0.55f) / 0.4f));
        needles(vm_lerp(p, q, 0.45f), q, 0.062f, 0.85f, 120, vm_mul(dark, shade), vm_mul(light, shade));
        needles(vm_lerp(p, q, 0.85f), q, 0.070f, 0.45f, 60, vm_mul(dark, shade), vm_mul(light, shade));
    }
}

static void paint_rowan(void) {
    paint_leaves(&(leaves_t){ LEAF_OVAL, 0.042f, 0.36f, 0.010f, 0x2D351F, 0x485331 });
    for (int k = 0; k < 5; k++) {
        const vec2_t c = vec2(rnd(0.25f, 0.75f), rnd(0.3f, 0.8f));
        for (int i = 0; i < 30; i++) {
            const vec2_t p = polar(c, rnd(0.0f, 6.28f), rnd(0.0f, 0.034f));
            const vec3_t red = vary(0x7E2414, 0xA83C1E);
            stroke(p, p, 0.0048f, 0.0048f, red, red);
        }
    }
}

static void paint_apple(void) {
    paint_leaves(&(leaves_t){ LEAF_OVAL, 0.056f, 0.58f, 0.019f, 0x2F3821, 0x4C5637 });
    for (int i = 0; i < 6; i++) {
        const vec2_t p = vec2(rnd(0.25f, 0.75f), rnd(0.25f, 0.8f));
        const vec3_t c = vary(0x8C3A22, 0x9C8A40);
        stroke(p, p, 0.019f, 0.019f, c, c);
    }
}

// The end is a cone: small scales like roof tiles, the lowest ones are drawn first.
static void hop_cone(vec2_t p, float angle, float len) {
    const float shade = rnd(0.75f, 1.1f);
    for (int i = 0; i < 6; i++) {
        const float t = 1.0f - step01(i, 6), wide = 0.30f * len * sinf(VECMATH_PI * mix(0.25f, 0.92f, t));
        for (int k = -1; k <= 1; k++) {
            const vec2_t q = polar(polar(p, angle, 0.72f * t * len), angle + 0.5f * VECMATH_PI, (float)k * 0.6f * wide);
            const vec3_t c = vm_mul(vary(0x586741, 0x77875A), shade * (k == 0 ? 1.0f : 0.82f));
            leaf(q, angle + 0.35f * (float)k, 0.38f * len, 1.5f * wide, LEAF_OVAL, c);
        }
    }
}

static void paint_hop(void) {
    paint_leaves(&(leaves_t){ LEAF_MAPLE, 0.135f, 0.0f, 0.070f, 0x28301B, 0x414D2A });
    brush.ao = 1.0f;
    for (int i = 0; i < 11; i++) {
        const vec2_t c = vec2(rnd(0.22f, 0.78f), rnd(0.28f, 0.84f));
        const int num = 2 + (int)rnd(0.0f, 2.99f);
        for (int k = 0; k < num; k++) {
            hop_cone(polar(c, rnd(0.0f, 6.28f), rnd(0.03f, 0.075f)), UP + rnd(-0.5f, 0.5f), rnd(0.052f, 0.070f));
        }
    }
}

static void paint_fern(void) {
    // the fronds in the back are painted first
    for (int f = 0; f < 9; f++) {
        const float front = step01(f, 9);
        const float lean = ((float)((f * 4) % 9) - 4.0f) * 0.24f + rnd(-0.08f, 0.08f);
        vec2_t p = vec2(0.5f + 0.04f * lean, 0.0f);
        float a = UP - 0.35f * lean;
        const int num = 44;
        const float len = (0.92f - 0.16f * fabsf(lean)) * rnd(0.78f, 1.0f);
        const vec3_t color = vm_mul(vary(0x2F3D20, 0x54653A), mix(0.45f, 1.1f, front));
        brush.ao = mix(0.35f, 1.0f, front);
        for (int i = 0; i < num; i++) {
            const float t = step01(i, num);
            const vec2_t q = polar(p, a, len / (float)num);
            stroke(p, q, 0.0035f, 0.0025f, color, color);
            const float l = 0.15f * sinf(VECMATH_PI * powf(sat(t * 0.90f + 0.09f), 0.65f));
            for (int side = -1; side <= 1 && t > 0.12f; side += 2) {
                const float dir = a + (float)side * rnd(1.10f, 1.25f);
                leaf(p, dir, l, 0.016f, LEAF_OAK, vm_mul(color, side < 0 ? 0.85f : 1.05f));
            }
            p = q;
            a -= lean * 0.052f;
        }
    }
}

static void blade(float x, float lean, float len, float width, vec3_t color) {
    vec2_t p = vec2(x, 0.0f);
    float a = UP - lean * 0.4f;
    const int num = 8;
    tilt_brush(0.8f);
    for (int i = 0; i < num; i++) {
        const float t = (float)i / num;
        const vec2_t q = polar(p, a, len / (float)num);
        const float w0 = width * (1.0f - t * 0.9f), w1 = width * (1.0f - (t + 1.0f / num) * 0.9f);
        stroke(p, q, w0, w1, vm_mul(color, 0.45f + 0.6f * t), vm_mul(color, 0.45f + 0.6f * (t + 0.125f)));
        p = q;
        a -= lean * 0.22f;
    }
}

static void paint_grass(int num, float min_len, float width, float dry, uint32_t dark, uint32_t light) {
    for (int i = 0; i < num; i++) {
        const float x = rnd(0.12f, 0.88f);
        // the first ones are behind the others
        brush.ao = mix(0.45f, 1.0f, step01(i, num));
        const vec3_t color = rnd(0.0f, 1.0f) < dry ? vary(0x5C4F36, 0x887A58) : vary(dark, light);
        blade(x, (x - 0.5f) * 1.2f + rnd(-0.7f, 0.7f), rnd(min_len, 0.95f), width * rnd(0.7f, 1.2f), color);
    }
}

// Only one species grows in each cell. The cards stand upright, so the flowers are seen from the side.
static void flower_grass(int num) {
    paint_grass(num, 0.25f, 0.005f, 0.3f, 0x2A331E, 0x485335);
    brush.ao = 1.0f;
}

// Returns the position at 't', the stem starts near the middle of the lower edge and is a bit bent.
static vec2_t stem_point(vec2_t top, float t) {
    const float x0 = mix(top.x, 0.5f, 0.45f);
    return vec2(mix(x0, top.x, t * t), top.y * t);
}

static void stem(vec2_t top, float radius, uint32_t tint) {
    enum { NUM = 8 };
    const vec3_t c = srgb_to_linear(tint);
    for (int i = 0; i < NUM; i++) {
        stroke(stem_point(top, (float)i / NUM), stem_point(top, (float)(i + 1) / NUM), radius, 0.9f * radius, c, c);
    }
}

// Wig knapweed (Centaurea pseudophrygia): purple, the brown fringes below the petals look like a wig.
static void knapweed_head(vec2_t p, float size) {
    for (int i = 0; i < 26; i++) {
        const float a = UP + rnd(-1.45f, 1.45f), len = size * (0.85f + 0.55f * fabsf(a - UP)) * rnd(0.75f, 1.1f);
        const vec3_t c = vary(0x6A2468, 0xA84C98);
        stroke(polar(p, a, 0.3f * size), polar(p, a, len), 0.0030f, 0.0026f, c, c);
    }
    const vec2_t cup = vec2(p.x, p.y - 0.25f * size);
    stroke(cup, p, 0.40f * size, 0.34f * size, srgb_to_linear(0x3A2A1C), srgb_to_linear(0x4C3824));
    for (int i = 0; i < 22; i++) {
        const float a = rnd(0.0f, 6.28f);
        const vec3_t c = vary(0x4A3420, 0x7A5C3A);
        stroke(polar(cup, a, 0.25f * size), polar(cup, a, 0.56f * size), 0.0016f, 0.0010f, c, c);
    }
}

static void paint_knapweed(void) {
    flower_grass(60);
    for (int i = 0; i < 7; i++) {
        const vec2_t top = vec2(0.14f + 0.72f * step01(i, 7) + rnd(-0.04f, 0.04f), rnd(0.60f, 0.92f));
        stem(top, 0.0042f, 0x475331);
        for (int k = 0; k < 5; k++) {
            const float side = (k & 1) ? 1.0f : -1.0f;
            leaf(stem_point(top, 0.15f + 0.15f * (float)k), UP - side * rnd(0.5f, 1.0f), 0.11f - 0.012f * (float)k,
                0.026f, LEAF_OVAL, vary(0x323D22, 0x4B5733));
        }
        if (i & 1) {
            // a second head on a side branch
            const vec2_t from = stem_point(top, 0.68f), to = polar(from, UP - rnd(-0.7f, 0.7f), 0.16f);
            stroke(from, to, 0.0034f, 0.0030f, srgb_to_linear(0x475331), srgb_to_linear(0x475331));
            knapweed_head(to, 0.034f);
        }
        knapweed_head(top, rnd(0.040f, 0.048f));
    }
}

// Harebell (Campanula rotundifolia): the bells hang from very thin stems.
static void paint_harebell(void) {
    flower_grass(70);
    for (int i = 0; i < 10; i++) {
        const vec2_t top = vec2(rnd(0.12f, 0.88f), rnd(0.55f, 0.94f));
        stem(top, 0.0024f, 0x54623D);
        const int num = 2 + rng_int(&rng, 3);
        for (int k = 0; k < num; k++) {
            const float side = ((k + i) & 1) ? 1.0f : -1.0f;
            const vec2_t from = stem_point(top, 1.0f - 0.11f * (float)k), p = polar(from, UP - side * 1.2f, 0.028f);
            stroke(from, p, 0.0018f, 0.0018f, srgb_to_linear(0x54623D), srgb_to_linear(0x54623D));
            const float len = rnd(0.044f, 0.056f), down = -UP + side * rnd(0.0f, 0.5f);
            const vec3_t c = vary(0x34349C, 0x5C58C4);
            for (int j = -2; j <= 2; j++) {
                // the tips are bent to the outside
                const vec2_t mid = polar(p, down + 0.20f * (float)j, 0.72f * len);
                stroke(p, mid, 0.0050f, 0.0062f, vm_mul(c, 0.75f), c);
                stroke(mid, polar(mid, down + 0.42f * (float)j, 0.30f * len), 0.0052f, 0.0014f, c, vm_mul(c, 1.10f));
            }
        }
    }
}

// Yarrow (Achillea millefolium): many small flowers in a flat umbel.
static void paint_yarrow(void) {
    flower_grass(60);
    for (int i = 0; i < 7; i++) {
        const vec2_t top = vec2(0.15f + 0.70f * step01(i, 7) + rnd(-0.04f, 0.04f), rnd(0.55f, 0.90f));
        const float size = rnd(0.055f, 0.080f);
        const vec3_t green = srgb_to_linear(0x4B593B);
        stem(top, 0.0040f, 0x4B593B);
        for (int k = 0; k < 6; k++) {
            // the leaves are like feathers
            const float a = UP + ((k & 1) ? 0.8f : -0.8f) * rnd(0.7f, 1.2f), len = 0.11f - 0.010f * (float)k;
            const vec2_t p = stem_point(top, 0.08f + 0.13f * (float)k);
            needles(p, polar(p, a, len), 0.016f, 1.0f, 46, srgb_to_linear(0x343F26), srgb_to_linear(0x505F3D));
        }
        for (int k = 0; k < 46; k++) {
            const float u = rnd(-1.0f, 1.0f);
            const vec2_t p = vec2(top.x + u * size, top.y + 0.022f * (1.0f - u * u) + rnd(-0.008f, 0.010f));
            if (k < 12) {
                stroke(vec2(top.x, top.y - 0.045f), p, 0.0020f, 0.0016f, green, green);
            }
            const vec3_t c = vm_mul(vary(0xB4AEA2, 0xD8D4C8), rnd(0.75f, 1.05f));
            stroke(p, p, 0.0066f, 0.0066f, c, c);
        }
    }
}

// European goldenrod (Solidago virgaurea), the ones from America are much higher.
static void paint_goldenrod(void) {
    flower_grass(90);
    for (int i = 0; i < 4; i++) {
        const vec2_t top = vec2(0.20f + 0.60f * step01(i, 4) + rnd(-0.07f, 0.07f), rnd(0.55f, 0.94f));
        stem(top, 0.0042f, 0x54432C);
        for (int k = 0; k < 7; k++) {
            const float side = (k & 1) ? 1.0f : -1.0f;
            leaf(stem_point(top, 0.08f + 0.075f * (float)k), UP - side * rnd(0.7f, 1.2f), 0.115f - 0.009f * (float)k,
                0.034f, LEAF_OVAL, vary(0x2E3A20, 0x485531));
        }
        for (int k = 0; k < 26; k++) {
            const float t = rnd(0.0f, 1.0f), wide = mix(0.036f, 0.010f, t);
            const vec2_t p = stem_point(top, mix(0.60f, 1.0f, t));
            const vec2_t q = vec2(p.x + rnd(-wide, wide), p.y + rnd(0.0f, 0.02f));
            // some are still closed or already withered
            const vec3_t c = k % 3 == 0 ? vary(0x5A5430, 0x74623A) : vary(0x8C6E1E, 0xB4943A);
            for (int j = 0; j < 3; j++) {
                const float a = 1.05f * (float)j + (float)k;
                stroke(polar(q, a, -0.0085f), polar(q, a, 0.0085f), 0.0022f, 0.0022f, c, c);
            }
        }
    }
}

// Tansy (Tanacetum vulgare): flat groups of yellow buttons on stiff stems.
static void paint_tansy(void) {
    flower_grass(45);
    for (int i = 0; i < 6; i++) {
        const vec2_t top = vec2(0.17f + 0.66f * step01(i, 6) + rnd(-0.04f, 0.04f), rnd(0.62f, 0.90f));
        const float size = rnd(0.055f, 0.080f);
        const vec3_t green = srgb_to_linear(0x495533);
        stem(top, 0.0050f, 0x54432C);
        for (int k = 0; k < 9; k++) {
            // the leaves are like feathers
            const float a = UP + ((k & 1) ? 0.9f : -0.9f) * rnd(0.7f, 1.1f), len = 0.15f - 0.010f * (float)k;
            const vec2_t p = stem_point(top, 0.08f + 0.085f * (float)k);
            needles(p, polar(p, a, len), 0.026f, 0.9f, 34, srgb_to_linear(0x2C3A1E), srgb_to_linear(0x4A5A2E));
        }
        for (int k = 0; k < 17; k++) {
            const float u = -1.0f + 2.0f * step01(k, 17);
            const vec2_t p = vec2(top.x + u * size, top.y + 0.026f * (1.0f - u * u) + rnd(-0.010f, 0.010f));
            stroke(vec2(top.x, top.y - 0.055f), p, 0.0020f, 0.0018f, green, green);
            // some are already brown
            const vec3_t c = k % 6 == 5 ? vary(0x3E3018, 0x54421E) : vary(0x865A08, 0xB07A10);
            stroke(vec2(p.x - 0.006f, p.y), vec2(p.x + 0.006f, p.y), 0.0088f, 0.0088f, vm_mul(c, 0.8f), c);
        }
    }
}

// Common toadflax (Linaria vulgaris): pale yellow with an orange lip, like snapdragons.
static void paint_toadflax(void) {
    flower_grass(70);
    for (int i = 0; i < 8; i++) {
        const vec2_t top = vec2(0.14f + 0.72f * step01(i, 8) + rnd(-0.04f, 0.04f), rnd(0.60f, 0.92f));
        stem(top, 0.0036f, 0x53613F);
        for (int k = 0; k < 22; k++) {
            // many narrow leaves
            const float side = (k & 1) ? 1.0f : -1.0f;
            leaf(stem_point(top, 0.06f + 0.026f * (float)k), UP - side * rnd(0.4f, 0.9f), rnd(0.07f, 0.10f), 0.010f,
                LEAF_OVAL, vary(0x3C4A30, 0x596949));
        }
        const int num = 14;
        for (int k = 0; k < num; k++) {
            const float t = step01(k, num), side = (k & 1) ? 1.0f : -1.0f, size = mix(1.0f, 0.45f, t);
            const vec2_t p = stem_point(top, mix(0.66f, 1.0f, t)), q = polar(p, UP - 1.15f * side, 0.026f * size);
            const vec3_t c = vary(0x92802E, 0xB2A24A), lip = srgb_to_linear(0xA85A0C);
            // the spur hangs down
            stroke(q, polar(q, -UP + 0.3f * side, 0.034f * size), 0.0042f * size, 0.0012f, c, vm_mul(c, 0.8f));
            stroke(q, polar(q, UP - 0.5f * side, 0.022f * size), 0.0105f * size, 0.0080f * size, c, c);
            const vec2_t mouth = polar(q, -0.4f + (side < 0.0f ? VECMATH_PI + 0.8f : 0.0f), 0.009f * size);
            stroke(mouth, mouth, 0.0058f * size, 0.0058f * size, lip, lip);
        }
    }
}

// Field scabious (Knautia arvensis): flat, lilac heads on long stems which have nearly no leaves.
static void paint_scabious(void) {
    flower_grass(75);
    for (int i = 0; i < 8; i++) {
        const vec2_t top = vec2(0.13f + 0.74f * step01(i, 8) + rnd(-0.04f, 0.04f), rnd(0.55f, 0.93f));
        const float size = rnd(0.038f, 0.052f);
        stem(top, 0.0032f, 0x505E3B);
        for (int k = 0; k < 4; k++) {
            leaf(stem_point(top, 0.06f + 0.09f * (float)k), UP + ((k & 1) ? 0.9f : -0.9f) * rnd(0.7f, 1.1f), 0.13f,
                0.030f, LEAF_OAK, vary(0x333F24, 0x4D5B37));
        }
        if (i % 4 == 3) {
            // only the seeds are left
            const vec3_t c = srgb_to_linear(0x6A5E40);
            stroke(top, top, 0.018f, 0.018f, c, c);
            continue;
        }
        // seen from the side: the petals at the edge are longer
        for (int k = 0; k < 54; k++) {
            const float a = rnd(0.0f, 6.28f), r = rnd(0.35f, 1.0f);
            const vec2_t p = vec2(top.x + r * size * cosf(a), top.y + 0.42f * r * size * sinf(a) + 0.010f);
            const vec3_t c = vm_mul(vary(0x54448E, 0x7E68B0), mix(0.75f, 1.1f, r));
            stroke(vm_lerp(top, p, 0.7f), p, 0.0040f, 0.0056f, c, c);
        }
        const vec3_t green = srgb_to_linear(0x485535);
        stroke(vec2(top.x - 0.4f * size, top.y - 0.006f), vec2(top.x + 0.4f * size, top.y - 0.006f), 0.006f, 0.006f,
            green, green);
    }
}

// Mugwort (Artemisia vulgaris): the highest one, with red stems and thousands of very small, gray flowers.
static void paint_mugwort(void) {
    flower_grass(35);
    for (int i = 0; i < 6; i++) {
        const vec2_t top = vec2(0.20f + 0.60f * step01(i, 6) + rnd(-0.05f, 0.05f), rnd(0.72f, 0.95f));
        stem(top, 0.0050f, 0x5A382C);
        for (int k = 0; k < 10; k++) {
            const float side = (k & 1) ? 1.0f : -1.0f;
            leaf(stem_point(top, 0.08f + 0.06f * (float)k), UP - side * rnd(0.6f, 1.1f), 0.12f - 0.006f * (float)k,
                0.050f, LEAF_OAK, vary(0x2E3A24, 0x485738));
        }
        for (int k = 0; k < 13; k++) {
            const float t = step01(k, 13), side = (k & 1) ? 1.0f : -1.0f, len = mix(0.13f, 0.03f, t);
            const vec2_t p = stem_point(top, mix(0.48f, 1.0f, t)), q = polar(p, UP - 0.55f * side, len);
            stroke(p, q, 0.0022f, 0.0014f, srgb_to_linear(0x46302A), srgb_to_linear(0x4C4232));
            for (int j = 0; j < 12; j++) {
                const vec2_t b = vm_lerp(p, q, step01(j, 12));
                const vec2_t e = vec2(b.x + rnd(-0.009f, 0.009f), b.y + rnd(-0.006f, 0.006f));
                const vec3_t c = vary(0x3A3C28, 0x5A5640);
                stroke(b, e, 0.0036f, 0.0044f, c, c);
            }
        }
    }
}

// Horse mint (Mentha longifolia): many upright stems with narrow leaves in pairs, and slim lilac spikes at the top.
static void paint_mint(void) {
    flower_grass(40);
    for (int i = 0; i < 11; i++) {
        // the ones in the front are lower
        const float front = step01(i, 11);
        const vec2_t top = vec2(0.5f + 0.37f * sinf(2.4f * (float)i) + rnd(-0.04f, 0.04f),
            mix(0.92f, 0.62f, front) + rnd(-0.05f, 0.05f));
        brush.ao = mix(0.70f, 1.0f, front);
        stem(top, 0.0042f, 0x59603F);
        for (int k = 0; k < 9; k++) {
            const float t = step01(k, 9), len = mix(0.125f, 0.060f, t);
            const vec2_t p = stem_point(top, mix(0.14f, 0.80f, t));
            const vec3_t c = vary(0x3A4831, 0x5D6B50);
            // each pair is turned against the next one, so every second one is seen from the front
            const float turn = (k & 1) ? 0.55f : 1.0f;
            for (int j = -1; j <= 1; j += 2) {
                const float a = UP + (float)j * mix(1.25f, 0.85f, t) * mix(1.0f, turn, 0.4f) + rnd(-0.15f, 0.15f);
                leaf(p, a, turn * len, 0.27f * len, LEAF_OVAL, c);
            }
        }
        // the spike in the middle is the longest, and all of them get thinner to the top
        for (int k = 0; k < 3; k++) {
            const float side = (float)(k - 1), len = k == 1 ? rnd(0.15f, 0.19f) : rnd(0.07f, 0.10f);
            const vec2_t from = stem_point(top, 0.83f), base = k == 1 ? from : polar(from, UP - 0.55f * side, 0.045f);
            // the middle one goes on in the direction of the stem
            const float a = k == 1 ? atan2f(top.y - from.y, top.x - from.x) : UP - 0.15f * side;
            const vec3_t green = srgb_to_linear(0x59603F);
            stroke(from, base, 0.0022f, 0.0018f, green, green);
            const bool over = (i + k) % 3 == 0;
            for (int j = 0; j < 70; j++) {
                const float t = rnd(0.0f, 1.0f), w = mix(0.0125f, 0.0040f, t * t);
                const vec2_t c0 = polar(base, a, t * len);
                const vec2_t e = vec2(c0.x + rnd(-w, w), c0.y + rnd(-0.003f, 0.003f));
                // the lowest flowers of a spike are over first
                const bool brown = over || t < rnd(0.0f, 0.8f);
                const vec3_t c = brown ? vary(0x4A4434, 0x665C4A) : vary(0x6E5068, 0x927488);
                stroke(e, e, 0.0032f, 0.0032f, c, c);
            }
        }
    }
}

// Meadowsweet (Filipendula ulmaria): red stems with clouds of cream flowers. Most of them are seeds in September.
static void paint_meadowsweet(void) {
    flower_grass(40);
    for (int i = 0; i < 6; i++) {
        const vec2_t top = vec2(0.17f + 0.66f * step01(i, 6) + rnd(-0.04f, 0.04f), rnd(0.70f, 0.90f));
        const vec3_t red = srgb_to_linear(0x5E3E2E);
        stem(top, 0.0046f, 0x5E3E2E);
        for (int k = 0; k < 6; k++) {
            // leaflets in pairs, and a larger one at the end
            const float side = (k & 1) ? 1.0f : -1.0f, len = 0.17f - 0.014f * (float)k;
            const vec2_t p = stem_point(top, 0.10f + 0.11f * (float)k);
            const vec2_t q = polar(p, UP - side * rnd(0.7f, 1.1f), len);
            const vec3_t c = vary(0x2C381E, 0x485630);
            stroke(p, q, 0.0022f, 0.0016f, red, red);
            for (int j = 1; j < 4; j++) {
                const vec2_t b = vm_lerp(p, q, 0.28f * (float)j);
                leaf(b, UP + 0.5f * side, 0.055f, 0.028f, LEAF_OVAL, c);
                leaf(b, UP - 2.1f * side, 0.055f, 0.028f, LEAF_OVAL, c);
            }
            leaf(q, UP - side * 1.1f, 0.075f, 0.050f, LEAF_MAPLE, c);
        }
        const bool blooms = i % 3 == 1;
        for (int k = 0; k < 9; k++) {
            const float side = (k & 1) ? 1.0f : -1.0f;
            const vec2_t p = stem_point(top, 0.86f + 0.016f * (float)k);
            const vec2_t q = polar(p, UP - side * rnd(0.1f, 0.9f), rnd(0.03f, 0.10f));
            stroke(p, q, 0.0020f, 0.0014f, red, red);
            for (int j = 0; j < 26; j++) {
                const vec2_t e = vec2(q.x + rnd(-0.028f, 0.028f), q.y + rnd(-0.016f, 0.024f));
                const vec3_t c = blooms ? vary(0x968C6C, 0xBCB494) : vary(0x4C4A28, 0x6A6238);
                stroke(e, e, 0.0027f, 0.0027f, c, c);
            }
        }
    }
}

// Wood angelica (Angelica sylvestris): as high as a man, with umbels like white balls on thick stems.
static void paint_angelica(void) {
    flower_grass(35);
    for (int i = 0; i < 3; i++) {
        const vec2_t top = vec2(0.24f + 0.26f * (float)i + rnd(-0.04f, 0.04f), rnd(0.74f, 0.90f));
        stem(top, 0.0085f, 0x5A4A42);
        for (int k = 0; k < 5; k++) {
            // the large leaves are divided twice
            const float side = ((k + i) & 1) ? 1.0f : -1.0f, len = 0.24f - 0.030f * (float)k;
            const vec2_t p = stem_point(top, 0.10f + 0.13f * (float)k);
            const vec2_t q = polar(p, UP - side * rnd(0.8f, 1.15f), len);
            const vec3_t c = vary(0x2E3C20, 0x4A5A34), green = srgb_to_linear(0x56603C);
            stroke(p, q, 0.0060f, 0.0022f, green, green);
            for (int j = 1; j <= 4; j++) {
                const vec2_t b = vm_lerp(p, q, 0.25f * (float)j);
                for (int n = 0; n < 2; n++) {
                    const float a = UP - side * 0.95f + (n ? 0.95f : -0.95f);
                    const vec2_t e = polar(b, a, 0.075f * (1.1f - 0.14f * (float)j));
                    stroke(b, e, 0.0018f, 0.0014f, green, green);
                    leaf(e, a, 0.050f, 0.026f, LEAF_OVAL, c);
                    leaf(vm_lerp(b, e, 0.5f), a + 0.9f, 0.042f, 0.022f, LEAF_OVAL, c);
                    leaf(vm_lerp(b, e, 0.5f), a - 0.9f, 0.042f, 0.022f, LEAF_OVAL, c);
                }
            }
        }
        for (int n = 0; n < 3; n++) {
            // most of them are already over
            const bool seeds = n == 0 ? i != 1 : (i + n) % 3 != 1;
            const float side = (float)(n == 0 ? 0 : (n == 1 ? -1 : 1)), size = n == 0 ? 0.080f : 0.056f;
            const vec2_t from = stem_point(top, n == 0 ? 0.90f : 0.72f);
            const vec2_t c0 = n == 0 ? top : polar(from, UP - 0.75f * side, 0.15f);
            const vec3_t green = srgb_to_linear(0x56603C);
            stroke(from, c0, 0.0045f, 0.0036f, green, green);
            for (int k = 0; k < 24; k++) {
                const float a = UP + mix(-1.35f, 1.35f, step01(k, 24)), up = rnd(0.80f, 1.0f) * size;
                const vec2_t e = vec2(c0.x + 1.15f * up * cosf(a), c0.y + 0.72f * up * sinf(a));
                stroke(c0, e, 0.0016f, 0.0014f, green, green);
                for (int j = 0; j < 9; j++) {
                    const vec2_t f = vec2(e.x + rnd(-0.012f, 0.012f), e.y + rnd(-0.007f, 0.008f));
                    const vec3_t c = seeds ? vary(0x5A5232, 0x766A40) : vary(0x8E8874, 0xB8B2A0);
                    stroke(f, f, 0.0038f, 0.0038f, c, c);
                }
            }
        }
    }
}

// Touch-me-not balsam (Impatiens noli-tangere): yellow trumpets hang below the leaves.
static void paint_balsam(void) {
    flower_grass(20);
    for (int i = 0; i < 7; i++) {
        const vec2_t top = vec2(0.16f + 0.68f * step01(i, 7) + rnd(-0.04f, 0.04f), rnd(0.60f, 0.90f));
        stem(top, 0.0060f, 0x6E7A4C);
        for (int k = 0; k < 13; k++) {
            const float side = (k & 1) ? 1.0f : -1.0f, t = step01(k, 13);
            const vec2_t p = stem_point(top, mix(0.28f, 1.0f, t));
            const vec2_t q = polar(p, UP - side * rnd(0.9f, 1.4f), 0.035f);
            stroke(p, q, 0.0016f, 0.0016f, srgb_to_linear(0x6E7A4C), srgb_to_linear(0x6E7A4C));
            leaf(q, UP - side * rnd(1.2f, 1.9f), rnd(0.085f, 0.115f), 0.046f, LEAF_OVAL, vary(0x36462A, 0x566A3E));
        }
        for (int k = 0; k < 4; k++) {
            const float side = (k & 1) ? 1.0f : -1.0f;
            const vec2_t p = stem_point(top, 0.52f + 0.13f * (float)k);
            const vec2_t q = polar(p, side > 0.0f ? -0.5f : 3.6f, 0.060f);
            const vec3_t c = vary(0xA8861C, 0xC8A42C);
            stroke(p, q, 0.0012f, 0.0012f, srgb_to_linear(0x6E7A4C), srgb_to_linear(0x6E7A4C));
            // wide at the mouth, with a thin spur at the other end
            const vec2_t spur = vec2(q.x - 0.030f * side, q.y + 0.004f);
            stroke(q, spur, 0.0120f, 0.0040f, c, vm_mul(c, 0.8f));
            stroke(spur, vec2(spur.x - 0.006f * side, spur.y - 0.016f), 0.0030f, 0.0012f, vm_mul(c, 0.8f), c);
            stroke(vec2(q.x + 0.004f * side, q.y - 0.012f), vec2(q.x + 0.006f * side, q.y + 0.012f), 0.0080f, 0.0070f,
                c, c);
        }
    }
}

// goes up a bit, and then hangs down
static void dry_leaf(vec2_t p, float dir, float len, vec3_t color) {
    enum { NUM = 6 };
    const float rise = rnd(0.9f, 1.5f), drop = rnd(1.4f, 2.6f);
    vec2_t a = p;
    for (int i = 1; i <= NUM; i++) {
        const float t = (float)i / NUM, r = 0.0040f * (1.05f - t);
        const vec2_t b = vec2(p.x + dir * len * t, p.y + len * (rise * t - drop * t * t));
        stroke(a, b, r + 0.0007f, r, vm_mul(color, 0.65f + 0.3f * t), vm_mul(color, 0.70f + 0.3f * t));
        a = b;
    }
}

// Few stalks with a lot of space between them, in different heights: medieval grain was sown by hand, and thin.
static void paint_grain(bool oats) {
    enum { NUM = 22 };
    for (int i = 0; i < NUM; i++) {
        const float t = step01(i, NUM), side = rnd(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f;
        // some are late, they are lower and still a bit green
        const bool late = rnd(0.0f, 1.0f) < 0.22f;
        const float x = rnd(0.10f, 0.90f), top = late ? rnd(0.42f, 0.62f) : rnd(0.62f, 0.84f);
        const vec3_t ripe = oats ? vary(0x5E5438, 0x8C7C52) : vary(0x805C38, 0xB59063);
        const vec3_t c = vm_mul(late ? vary(0x5C6038, 0x7E7A4A) : ripe, mix(0.32f, 0.62f, t));
        tilt_brush(0.5f);
        brush.ao = mix(0.55f, 1.0f, t);
        // the stalk bends more and more
        const float lean = rnd(-0.05f, 0.05f) + 0.02f * side;
        vec2_t p = vec2(x, 0.0f);
        for (int k = 1; k <= 5; k++) {
            const float h = 0.2f * (float)k;
            const vec2_t q = vec2(vm_clamp(x + lean * h * h + 0.018f * side * h * h * h, 0.06f, 0.94f), top * h);
            stroke(p, q, 0.0040f, 0.0032f, vm_mul(c, mix(0.55f, 0.95f, h - 0.2f)), vm_mul(c, mix(0.55f, 0.95f, h)));
            if (k == 2 || k == 3) {
                dry_leaf(q, (k == 2) == (side > 0.0f) ? 1.0f : -1.0f, rnd(0.05f, 0.12f), c);
            }
            p = q;
        }
        if (oats) {
            // loose, hanging
            for (int k = 0; k < 9; k++) {
                const vec2_t b = vec2(p.x + 0.004f * side * (float)k, p.y - 0.03f + 0.016f * (float)k);
                const float len = mix(0.055f, 0.015f, step01(k, 9)) * rnd(0.7f, 1.2f);
                const vec2_t e = polar(b, (k & 1) ? 0.25f : VECMATH_PI - 0.25f, len);
                stroke(b, e, 0.0016f, 0.0014f, c, c);
                leaf(e, -UP + rnd(-0.3f, 0.3f), 0.030f, 0.012f, LEAF_OVAL, c);
            }
        } else {
            // a ripe ear nods
            float a = UP - side * rnd(0.0f, 0.30f);
            const float bend = -side * rnd(0.00f, 0.11f);
            for (int k = 0; k < 12; k++) {
                const float s = (k & 1) ? 1.0f : -1.0f;
                leaf(p, a + 0.36f * s, 0.022f, 0.0095f, LEAF_OVAL, c);
                stroke(p, polar(p, a + 0.16f * s, 0.045f), 0.0012f, 0.0007f, c, c);
                p = polar(p, a, 0.0088f);
                a += bend;
            }
        }
    }
}

static void paint_blueberry(void) {
    const vec3_t twig = srgb_to_linear(0x4B5B34);
    for (int i = 0; i < 16; i++) {
        stroke(vec2(rnd(0.4f, 0.6f), 0.0f), vec2(rnd(0.1f, 0.9f), rnd(0.4f, 0.85f)), 0.004f, 0.002f, twig, twig);
    }
    for (int i = 0; i < 460; i++) {
        const float t = step01(i, 460);
        const vec2_t p = vec2(rnd(0.08f, 0.92f), rnd(0.08f, 0.88f) * (1.0f - 0.3f * rnd(0.0f, 1.0f)));
        brush.ao = mix(0.4f, 1.0f, t);
        leaf(
            p, rnd(0.0f, VECMATH_PI), rnd(0.035f, 0.055f), 0.028f, LEAF_OVAL,
            vm_mul(vary(0x232A1D, 0x38412B), mix(0.5f, 1.1f, t))
        );
    }
}

static void branch(vec2_t p, float a, float len, float r, int depth) {
    const vec3_t c = vary(0x5E5548, 0x8A8070);
    const vec2_t q = polar(p, a, len);
    stroke(p, q, r, r * 0.65f, c, c);
    if (depth > 0) {
        for (int i = 0; i < 3; i++) {
            branch(vm_lerp(p, q, rnd(0.45f, 1.0f)), a + rnd(-0.8f, 0.8f), len * rnd(0.45f, 0.7f), r * 0.6f, depth - 1);
        }
    }
}

static void paint_cell(foliage_cell_t cell) {
    switch (cell) {
        case FOLIAGE_SPRUCE: paint_conifer(false); break;
        case FOLIAGE_FIR: paint_conifer(true); break;
        case FOLIAGE_BEECH: paint_leaves(&(leaves_t){ LEAF_OVAL, 0.058f, 0.62f, 0.019f, 0x2B331D, 0x45502D }); break;
        case FOLIAGE_OAK: paint_leaves(&(leaves_t){ LEAF_OAK, 0.074f, 0.62f, 0.023f, 0x2A321D, 0x434D2D }); break;
        case FOLIAGE_LINDEN: paint_leaves(&(leaves_t){ LEAF_HEART, 0.062f, 0.92f, 0.024f, 0x374125, 0x56643B }); break;
        case FOLIAGE_ROWAN: paint_rowan(); break;
        case FOLIAGE_APPLE: paint_apple(); break;
        case FOLIAGE_HAZEL: paint_leaves(&(leaves_t){ LEAF_HEART, 0.076f, 0.85f, 0.028f, 0x313B21, 0x4D5833 }); break;
        case FOLIAGE_FERN: paint_fern(); break;
        case FOLIAGE_GRASS: paint_grass(150, 0.30f, 0.0048f, 0.38f, 0x28301C, 0x4A5434); break;
        case FOLIAGE_KNAPWEED: paint_knapweed(); break;
        case FOLIAGE_HAREBELL: paint_harebell(); break;
        case FOLIAGE_YARROW: paint_yarrow(); break;
        case FOLIAGE_GOLDENROD: paint_goldenrod(); break;
        case FOLIAGE_TANSY: paint_tansy(); break;
        case FOLIAGE_TOADFLAX: paint_toadflax(); break;
        case FOLIAGE_SCABIOUS: paint_scabious(); break;
        case FOLIAGE_MUGWORT: paint_mugwort(); break;
        case FOLIAGE_MINT: paint_mint(); break;
        case FOLIAGE_MEADOWSWEET: paint_meadowsweet(); break;
        case FOLIAGE_ANGELICA: paint_angelica(); break;
        case FOLIAGE_BALSAM: paint_balsam(); break;
        case FOLIAGE_RYE: paint_grain(false); break;
        case FOLIAGE_OATS: paint_grain(true); break;
        case FOLIAGE_BLUEBERRY: paint_blueberry(); break;
        case FOLIAGE_SEDGE: paint_grass(60, 0.45f, 0.0095f, 0.25f, 0x343D20, 0x616D38); break;
        case FOLIAGE_DEAD: branch(vec2(0.5f, 0.0f), UP, 0.45f, 0.012f, 4); break;
        case FOLIAGE_MAPLE: paint_leaves(&(leaves_t){ LEAF_MAPLE, 0.078f, 0.0f, 0.032f, 0x2A321E, 0x424D2E }); break;
        case FOLIAGE_BIRCH: paint_leaves(&(leaves_t){ LEAF_HEART, 0.034f, 0.74f, 0.012f, 0x303920, 0x4E5936 }); break;
        case FOLIAGE_PINE: paint_pine(); break;
        case FOLIAGE_ALDER: paint_leaves(&(leaves_t){ LEAF_HEART, 0.054f, 0.90f, 0.021f, 0x252D1C, 0x3C462A }); break;
        case FOLIAGE_WILLOW: paint_leaves(&(leaves_t){ LEAF_OVAL, 0.066f, 0.20f, 0.011f, 0x36402B, 0x5A6946 }); break;
        case FOLIAGE_SALLOW: paint_leaves(&(leaves_t){ LEAF_OVAL, 0.060f, 0.52f, 0.021f, 0x323B28, 0x535E41 }); break;
        case FOLIAGE_ASPEN: paint_leaves(&(leaves_t){ LEAF_HEART, 0.040f, 1.00f, 0.017f, 0x313B28, 0x515C3E }); break;
        case FOLIAGE_HOP: paint_hop(); break;
        case FOLIAGE_THORN: paint_leaves(&(leaves_t){ LEAF_OVAL, 0.046f, 0.60f, 0.017f, 0x2E3520, 0x485234 }); break;
        default: break;
    }
}

//=== texture ==================================================================
// scales alpha so that the same area is visible in all mip levels
static float alpha_scale(const pixel_t* p, int size, float want) {
    enum { NUM = 256 };
    int bins[NUM] = { 0 };
    for (int i = 0; i < size * size; i++) {
        bins[clampi((int)(p[i].a * NUM), 0, NUM - 1)]++;
    }
    int bin = NUM - 1;
    for (int num = bins[bin]; bin > 0 && (float)num < want * (float)(size * size); num += bins[bin]) {
        bin--;
    }
    return fminf(4.0f, 0.5f * NUM / ((float)bin + 0.5f));
}

// powf() would be too slow for all the pixels
static uint8_t to_srgb(float x) {
    enum { NUM = 4096 };
    static uint8_t table[NUM];
    if (table[NUM - 1] == 0) {
        for (int i = 0; i < NUM; i++) {
            table[i] = to_u8(powf(((float)i + 0.5f) / NUM, 1.0f / 2.2f));
        }
    }
    return table[clampi((int)(x * NUM), 0, NUM - 1)];
}

static void write_color(uint8_t* dst, int dst_size, foliage_cell_t cell, const pixel_t* src, int size, float scale) {
    // the first row of the texture is the top, but the bottom of the cells is 0
    const int x0 = (cell % FOLIAGE_COLUMNS) * size, y0 = (cell / FOLIAGE_COLUMNS) * size;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            const pixel_t* p = &src[(size - 1 - y) * size + x];
            uint8_t* d = &dst[((y0 + y) * dst_size + x0 + x) * 4];
            d[0] = to_srgb(p->r);
            d[1] = to_srgb(p->g);
            d[2] = to_srgb(p->b);
            d[3] = to_u8(p->a * scale);
        }
    }
}

static void write_normal(uint8_t* dst, int dst_size, foliage_cell_t cell, const pixel_t* src, int size) {
    const int x0 = (cell % FOLIAGE_COLUMNS) * size, y0 = (cell / FOLIAGE_COLUMNS) * size;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            const pixel_t* p = &src[(size - 1 - y) * size + x];
            const float k = 0.5f / sqrtf(1.0f + p->nx * p->nx + p->ny * p->ny);
            uint8_t* d = &dst[((y0 + y) * dst_size + x0 + x) * 4];
            d[0] = to_u8(0.5f + k * p->nx);
            // the texture coordinates go down
            d[1] = to_u8(0.5f - k * p->ny);
            d[2] = to_u8(p->ao);
            d[3] = 255;
        }
    }
}

// The high herbs stand in the middle of much darker grass. With their real colors, they look like lamps.
static void darken_herbs(void) {
    for (int i = 0; i < CELL * CELL; i++) {
        pixel_t* p = &canvas[i];
        p->r *= 0.60f;
        p->g *= 0.60f;
        p->b *= 0.60f;
    }
}

static void average_background(void) {
    // transparent pixels need a similar color, it's visible at the edges
    float r = 0.0f, g = 0.0f, b = 0.0f, a = 1e-3f;
    for (int i = 0; i < CELL * CELL; i++) {
        const pixel_t* p = &canvas[i];
        r += p->r * p->a;
        g += p->g * p->a;
        b += p->b * p->a;
        a += p->a;
    }
    for (int i = 0; i < CELL * CELL; i++) {
        pixel_t* p = &canvas[i];
        const float t = smooth(0.0f, 0.9f, p->a);
        p->r = mix(r / a, p->r, t);
        p->g = mix(g / a, p->g, t);
        p->b = mix(b / a, p->b, t);
        p->ao = mix(0.7f, p->ao, t);
    }
}

static pixels_t make_pixels(int first_mip) {
    pixels_t res = {
        .width = WIDTH >> first_mip, .height = HEIGHT >> first_mip, .num_layers = 1, .num_mips = NUM_MIPS - first_mip,
    };
    for (int i = first_mip; i < NUM_MIPS; i++) {
        res.size += (size_t)(WIDTH >> i) * (size_t)(HEIGHT >> i) * 4;
    }
    res.data = malloc(res.size);
    return res;
}

// The smallest width at the end of a card if it's 'other' wide at the opposite end.
static float end_width(const float* rows, int num, float other, bool top) {
    float res = 0.0f;
    for (int i = 0; i < num; i++) {
        const float t = ((float)i + 0.5f) / (float)num, far = top ? 1.0f - t : t;
        if (rows[i] > other * far) {
            res = fmaxf(res, (rows[i] - other * far) / fmaxf(1.0f - far, 0.02f));
        }
    }
    return res;
}

static foliage_shape_t find_shape(void) {
    static float rows[CELL];
    for (int y = 0; y < CELL; y++) {
        rows[y] = 0.0f;
        for (int x = 0; x < CELL; x++) {
            if (canvas[y * CELL + x].a > 0.15f) {
                rows[y] = fmaxf(rows[y], fabsf(((float)x + 0.5f) / CELL - 0.5f) * 2.0f + 2.0f / CELL);
            }
        }
    }
    foliage_shape_t res = { { 1, 1, 1 }, { 1, 1 } };
    float best_two = 4.0f, best_one = 2.0f;
    for (int i = 0; i <= 20; i++) {
        const float w = (float)i / 20.0f;
        const float a = end_width(rows, CELL / 2, w, false), b = end_width(rows + CELL / 2, CELL / 2, w, true);
        if (a <= 1.0f && b <= 1.0f && a + 2.0f * w + b < best_two) {
            best_two = a + 2.0f * w + b;
            res.two[0] = a;
            res.two[1] = w;
            res.two[2] = b;
        }
        const float c = end_width(rows, CELL, w, false);
        if (c <= 1.0f && c + w < best_one) {
            best_one = c + w;
            res.one[0] = c;
            res.one[1] = w;
        }
    }
    return res;
}

const foliage_shape_t* foliage_shape(foliage_cell_t cell) {
    return &state.shapes[cell];
}

void foliage_paint(foliage_cell_t cell) {
    if (!state.color.data) {
        state.color = make_pixels(0);
        // it starts with the second mip level
        state.normal = make_pixels(1);
        canvas = malloc(CELL * CELL * sizeof(pixel_t));
    }
    for (int i = 0; i < CELL * CELL; i++) {
        canvas[i] = (pixel_t){ 0.06f, 0.09f, 0.03f, 0.0f, 0.0f, 0.0f, 0.7f };
    }
    rng = rng_init(hash_u32((uint32_t)cell + 500));
    brush.tilt = vec2(0, 0);
    brush.ao = 1.0f;
    paint_cell(cell);
    if (cell >= FOLIAGE_TANSY) {
        darken_herbs();
    }
    average_background();
    state.shapes[cell] = find_shape();
    int visible = 0;
    for (int i = 0; i < CELL * CELL; i++) {
        visible += canvas[i].a > 0.5f ? 1 : 0;
    }
    const float want = (float)visible / (CELL * CELL);
    uint8_t* dst = state.color.data;
    uint8_t* dst_normal = state.normal.data;
    for (int mip = 0; mip < NUM_MIPS; mip++) {
        const int s = CELL >> mip;
        if (mip > 0) {
            // in place, the result is always behind the next input
            for (int y = 0; y < s; y++) {
                for (int x = 0; x < s; x++) {
                    const float* p = &canvas[2 * y * 2 * s + 2 * x].r;
                    const float* q = p + 2 * s * NUM_CHANNELS;
                    float* d = &canvas[y * s + x].r;
                    for (int i = 0; i < NUM_CHANNELS; i++) {
                        d[i] = 0.25f * (p[i] + p[i + NUM_CHANNELS] + q[i] + q[i + NUM_CHANNELS]);
                    }
                }
            }
        }
        write_color(dst, WIDTH >> mip, cell, canvas, s, mip > 0 ? alpha_scale(canvas, s, want) : 1.0f);
        const size_t mip_size = (size_t)(WIDTH >> mip) * (size_t)(HEIGHT >> mip) * 4;
        dst += mip_size;
        if (mip > 0) {
            write_normal(dst_normal, WIDTH >> mip, cell, canvas, s);
            dst_normal += mip_size;
        }
    }
}

const char* foliage_name(foliage_cell_t cell) {
    static const char* names[NUM_FOLIAGE_CELLS] = {
        [FOLIAGE_SPRUCE] = "spruce", [FOLIAGE_FIR] = "fir", [FOLIAGE_BEECH] = "beech", [FOLIAGE_OAK] = "oak",
        [FOLIAGE_LINDEN] = "linden", [FOLIAGE_ROWAN] = "rowan", [FOLIAGE_APPLE] = "apple tree",
        [FOLIAGE_HAZEL] = "hazel", [FOLIAGE_FERN] = "fern", [FOLIAGE_GRASS] = "grass", [FOLIAGE_KNAPWEED] = "knapweed",
        [FOLIAGE_RYE] = "rye", [FOLIAGE_OATS] = "oats", [FOLIAGE_BLUEBERRY] = "blueberries",
        [FOLIAGE_SEDGE] = "sedge", [FOLIAGE_DEAD] = "dead twigs", [FOLIAGE_MAPLE] = "maple",
        [FOLIAGE_BIRCH] = "birch", [FOLIAGE_PINE] = "pine", [FOLIAGE_ALDER] = "alder",
        [FOLIAGE_WILLOW] = "crack willow", [FOLIAGE_SALLOW] = "goat willow", [FOLIAGE_ASPEN] = "aspen",
        [FOLIAGE_THORN] = "blackthorn", [FOLIAGE_HOP] = "hops", [FOLIAGE_HAREBELL] = "harebells",
        [FOLIAGE_YARROW] = "yarrow", [FOLIAGE_GOLDENROD] = "goldenrod",
        [FOLIAGE_TANSY] = "tansy", [FOLIAGE_TOADFLAX] = "toadflax", [FOLIAGE_SCABIOUS] = "field scabious",
        [FOLIAGE_MUGWORT] = "mugwort", [FOLIAGE_MINT] = "horse mint", [FOLIAGE_MEADOWSWEET] = "meadowsweet",
        [FOLIAGE_ANGELICA] = "wood angelica", [FOLIAGE_BALSAM] = "touch-me-not balsam",
    };
    return names[cell];
}

const pixels_t* foliage_color(void) {
    return &state.color;
}

const pixels_t* foliage_normal(void) {
    return &state.normal;
}

void foliage_free(void) {
    free(state.color.data);
    free(state.normal.data);
    free(canvas);
    canvas = 0;
    state.color = state.normal = (pixels_t){ 0 };
}

vec2_t foliage_uv(foliage_cell_t cell, float u, float v) {
    const float x = (float)(cell % FOLIAGE_COLUMNS), y = (float)(cell / FOLIAGE_COLUMNS);
    u = mix(BORDER, 1.0f - BORDER, u);
    v = mix(BORDER, 1.0f - BORDER, 1.0f - v);
    return vec2((x + u) / FOLIAGE_COLUMNS, (y + v) / FOLIAGE_ROWS);
}
