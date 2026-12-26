// LLM maintained
#include <stdlib.h>
#include "procgen/foliage.h"
#include "base/noise.h"
#include "base/rng.h"

#define CELL (512)
#define WIDTH (FOLIAGE_COLUMNS * CELL)
#define HEIGHT (FOLIAGE_ROWS * CELL)
#define NUM_MIPS (8)                // the last one has 4 pixels per cell
#define BORDER (4.0f / CELL)

typedef struct { float r, g, b, a; } pixel_t;

static struct {
    sg_view view;
    sg_sampler smp;
} state;

// the cell which is currently painted
static pixel_t* canvas;
static rng_t rng;

static float rnd(float lo, float hi) {
    return rng_range(&rng, lo, hi);
}

static void put(int x, int y, vec3_t color, float coverage) {
    pixel_t* p = &canvas[y * CELL + x];
    p->r = mix(p->r, color.x, coverage);
    p->g = mix(p->g, color.y, coverage);
    p->b = mix(p->b, color.z, coverage);
    p->a = p->a + (1.0f - p->a) * coverage;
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
                put(x, y, vm_lerp(ca, cb, t), cov);
            }
        }
    }
}

typedef enum { LEAF_OVAL, LEAF_OAK, LEAF_HEART, LEAF_MAPLE } leaf_shape_t;

static float leaf_width(leaf_shape_t shape, float t) {
    switch (shape) {
        case LEAF_OAK: return powf(sinf(VECMATH_PI * powf(t, 1.35f)), 0.7f) * (0.72f + 0.28f * cosf(t * 24.0f));
        case LEAF_HEART: return powf(sinf(VECMATH_PI * powf(t, 0.55f)), 0.8f) * mix(1.1f, 0.85f, t);
        default: return powf(sinf(VECMATH_PI * powf(t, 0.85f)), 0.85f);
    }
}

static void leaf(vec2_t pos, float angle, float len, float width, leaf_shape_t shape, vec3_t color) {
    const float c = cosf(angle), s = sinf(angle);
    const int x0 = clampi((int)((pos.x - len) * CELL), 1, CELL - 2),
              x1 = clampi((int)((pos.x + len) * CELL), 1, CELL - 2);
    const int y0 = clampi((int)((pos.y - len) * CELL), 0, CELL - 2),
              y1 = clampi((int)((pos.y + len) * CELL), 0, CELL - 2);
    const float light = rnd(0.72f, 1.2f);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const float px = ((float)x + 0.5f) / CELL - pos.x, py = ((float)y + 0.5f) / CELL - pos.y;
            const float t = (px * c + py * s) / len, v = -px * s + py * c;
            if (t <= 0.0f || t >= 1.0f) {
                continue;
            }
            const float w = 0.5f * width * leaf_width(shape, t);
            const float cov = sat((w - fabsf(v)) * CELL + 0.5f);
            if (cov <= 0.0f) {
                continue;
            }
            // middle rib, side ribs, and one half is brighter than the other
            const float rib = smooth(1.4f / CELL, 0.3f / CELL, fabsf(v));
            const float side = 0.5f + 0.5f * cosf((t * 9.0f - fabsf(v) / width * 3.0f) * 2.0f * VECMATH_PI);
            const float shade = light * (v > 0.0f ? 1.08f : 0.9f) * (0.92f + 0.10f * side) + 0.25f * rib;
            put(x, y, vm_mul(color, shade), cov);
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
        needles(
            r, polar(r, angle + side * spread * rnd(0.75f, 1.2f), l), 0.0125f, 0.95f, 8 + (int)(l * 420.0f),
            vm_mul(dark, shade), vm_mul(light, shade)
        );
    }
    needles(p, q, 0.0135f, 0.95f, 10 + (int)(len * 420.0f), dark, light);
}

static void paint_conifer(bool fir) {
    const vec3_t dark = srgb_to_linear(fir ? 0x172019 : 0x171E15), light = srgb_to_linear(fir ? 0x2E3A2E : 0x323B26);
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
    const vec3_t wood = srgb_to_linear(0x6B4B36), dark = srgb_to_linear(0x1C261D), light = srgb_to_linear(0x46533E);
    for (int i = 0; i < 30; i++) {
        const float t = step01(i, 30), side = (i & 1) ? 1.0f : -1.0f;
        const vec2_t p = vec2(0.5f, 0.05f + 0.62f * t);
        const float angle = UP - side * mix(1.25f, 0.15f, t) * rnd(0.6f, 1.2f), len = mix(0.36f, 0.22f, t);
        const vec2_t q = polar(p, angle, len * rnd(0.55f, 1.05f));
        const float shade = rnd(0.55f, 1.1f);
        stroke(vec2(0.5f, 0.0f), p, 0.008f, 0.004f, wood, wood);
        stroke(p, q, 0.004f, 0.002f, wood, wood);
        needles(vm_lerp(p, q, 0.45f), q, 0.062f, 0.85f, 120, vm_mul(dark, shade), vm_mul(light, shade));
        needles(vm_lerp(p, q, 0.85f), q, 0.070f, 0.45f, 60, vm_mul(dark, shade), vm_mul(light, shade));
    }
}

static void paint_rowan(void) {
    paint_leaves(&(leaves_t){ LEAF_OVAL, 0.042f, 0.36f, 0.010f, 0x343F25, 0x55603A });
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
    paint_leaves(&(leaves_t){ LEAF_OVAL, 0.056f, 0.58f, 0.019f, 0x374128, 0x5A6441 });
    for (int i = 0; i < 6; i++) {
        const vec2_t p = vec2(rnd(0.25f, 0.75f), rnd(0.25f, 0.8f));
        const vec3_t c = vary(0x8C3A22, 0x9C8A40);
        stroke(p, p, 0.019f, 0.019f, c, c);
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
        const vec3_t color = vm_mul(vary(0x242D1B, 0x3F482C), mix(0.45f, 1.1f, front));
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
        const vec3_t color = rnd(0.0f, 1.0f) < dry ? vary(0x5C4F36, 0x887A58) : vary(dark, light);
        blade(x, (x - 0.5f) * 1.2f + rnd(-0.7f, 0.7f), rnd(min_len, 0.95f), width * rnd(0.7f, 1.2f), color);
    }
}

static void paint_flowers(void) {
    paint_grass(80, 0.3f, 0.005f, 0.3f, 0x2A331E, 0x4C5134);
    static const uint32_t colors[4] = { 0xB9B5A8, 0xA08A44, 0x6A5474, 0xB9B5A8 };
    for (int i = 0; i < 11; i++) {
        const vec2_t p = vec2(rnd(0.12f, 0.88f), rnd(0.45f, 0.92f));
        stroke(vec2(mix(p.x, 0.5f, 0.3f), 0.0f), p, 0.004f, 0.003f, srgb_to_linear(0x454F31), srgb_to_linear(0x515B39));
        const vec3_t c = srgb_to_linear(colors[rng_int(&rng, 4)]);
        for (int k = 0; k < 6; k++) {
            leaf(p, step_angle(k, 6) + 0.2f, 0.032f, 0.022f, LEAF_OVAL, c);
        }
        stroke(p, p, 0.008f, 0.008f, srgb_to_linear(0xC09020), srgb_to_linear(0xC09020));
    }
}

static void paint_grain(bool oats) {
    for (int i = 0; i < 44; i++) {
        const float x = rnd(0.08f, 0.92f), top = rnd(0.62f, 0.86f), lean = rnd(-0.07f, 0.07f);
        const vec3_t c =
            vm_mul(oats ? vary(0x5E5238, 0x7A6C4C) : vary(0x745934, 0x95784C), mix(0.30f, 0.62f, step01(i, 44)));
        const vec2_t p = vec2(x + lean, top);
        stroke(vec2(x, 0.0f), p, 0.0042f, 0.003f, vm_mul(c, 0.55f), c);
        if (oats) {
            // loose, hanging
            for (int k = 0; k < 9; k++) {
                const vec2_t b = vec2(p.x, p.y - 0.022f * (float)k + 0.1f);
                const vec2_t e = polar(b, (k & 1) ? -0.35f : VECMATH_PI + 0.35f, rnd(0.02f, 0.05f));
                stroke(b, e, 0.0018f, 0.0018f, c, c);
                leaf(e, -UP + rnd(-0.3f, 0.3f), 0.030f, 0.013f, LEAF_OVAL, c);
            }
        } else {
            const float a = UP - lean * 6.0f;
            for (int k = 0; k < 11; k++) {
                const vec2_t b = polar(p, a, 0.0105f * (float)k);
                leaf(b, a + ((k & 1) ? 0.45f : -0.45f), 0.026f, 0.013f, LEAF_OVAL, c);
                stroke(b, polar(b, a + ((k & 1) ? 0.22f : -0.22f), 0.055f), 0.0013f, 0.0008f, c, c);
            }
        }
    }
}

static void paint_blueberry(void) {
    const vec3_t twig = srgb_to_linear(0x4C5B34);
    for (int i = 0; i < 16; i++) {
        stroke(vec2(rnd(0.4f, 0.6f), 0.0f), vec2(rnd(0.1f, 0.9f), rnd(0.4f, 0.85f)), 0.004f, 0.002f, twig, twig);
    }
    for (int i = 0; i < 460; i++) {
        const float t = step01(i, 460);
        const vec2_t p = vec2(rnd(0.08f, 0.92f), rnd(0.08f, 0.88f) * (1.0f - 0.3f * rnd(0.0f, 1.0f)));
        leaf(
            p, rnd(0.0f, VECMATH_PI), rnd(0.035f, 0.055f), 0.028f, LEAF_OVAL,
            vm_mul(vary(0x232A1D, 0x3B402A), mix(0.5f, 1.1f, t))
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
        case FOLIAGE_BEECH: paint_leaves(&(leaves_t){ LEAF_OVAL, 0.058f, 0.62f, 0.019f, 0x354024, 0x59643A }); break;
        case FOLIAGE_OAK: paint_leaves(&(leaves_t){ LEAF_OAK, 0.074f, 0.62f, 0.023f, 0x333D23, 0x525C36 }); break;
        case FOLIAGE_LINDEN: paint_leaves(&(leaves_t){ LEAF_HEART, 0.062f, 0.92f, 0.024f, 0x3A4527, 0x5F6A3E }); break;
        case FOLIAGE_ROWAN: paint_rowan(); break;
        case FOLIAGE_APPLE: paint_apple(); break;
        case FOLIAGE_HAZEL: paint_leaves(&(leaves_t){ LEAF_HEART, 0.076f, 0.85f, 0.028f, 0x394427, 0x5B663D }); break;
        case FOLIAGE_FERN: paint_fern(); break;
        case FOLIAGE_GRASS: paint_grass(150, 0.30f, 0.0048f, 0.38f, 0x28301C, 0x4E5233); break;
        case FOLIAGE_FLOWERS: paint_flowers(); break;
        case FOLIAGE_RYE: paint_grain(false); break;
        case FOLIAGE_OATS: paint_grain(true); break;
        case FOLIAGE_BLUEBERRY: paint_blueberry(); break;
        case FOLIAGE_SEDGE: paint_grass(110, 0.5f, 0.0055f, 0.30f, 0x28311F, 0x48512F); break;
        case FOLIAGE_DEAD: branch(vec2(0.5f, 0.0f), UP, 0.45f, 0.012f, 4); break;
        case FOLIAGE_MAPLE: paint_leaves(&(leaves_t){ LEAF_MAPLE, 0.078f, 0.0f, 0.032f, 0x323D24, 0x515C37 }); break;
        case FOLIAGE_BIRCH: paint_leaves(&(leaves_t){ LEAF_HEART, 0.034f, 0.74f, 0.012f, 0x364022, 0x58623A }); break;
        case FOLIAGE_PINE: paint_pine(); break;
        case FOLIAGE_ALDER: paint_leaves(&(leaves_t){ LEAF_HEART, 0.054f, 0.90f, 0.021f, 0x2D3822, 0x4B5633 }); break;
        case FOLIAGE_WILLOW: paint_leaves(&(leaves_t){ LEAF_OVAL, 0.066f, 0.20f, 0.011f, 0x3C4632, 0x6A7354 }); break;
        case FOLIAGE_SALLOW: paint_leaves(&(leaves_t){ LEAF_OVAL, 0.060f, 0.52f, 0.021f, 0x3A442E, 0x646C4C }); break;
        case FOLIAGE_ASPEN: paint_leaves(&(leaves_t){ LEAF_HEART, 0.040f, 1.00f, 0.017f, 0x3A4530, 0x626D4B }); break;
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

static void write_mip(uint8_t* dst, int dst_size, int cell, const pixel_t* src, int size, float scale) {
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
    }
}

void foliage_init(void) {
    size_t size = 0;
    for (int i = 0; i < NUM_MIPS; i++) {
        size += (size_t)(WIDTH >> i) * (size_t)(HEIGHT >> i) * 4;
    }
    uint8_t* data = malloc(size);
    canvas = malloc(CELL * CELL * sizeof(pixel_t));
    for (int cell = 0; cell < NUM_FOLIAGE_CELLS; cell++) {
        for (int i = 0; i < CELL * CELL; i++) {
            canvas[i] = (pixel_t){ 0.06f, 0.09f, 0.03f, 0.0f };
        }
        rng = rng_init(hash_u32((uint32_t)cell + 500));
        paint_cell((foliage_cell_t)cell);
        average_background();
        int visible = 0;
        for (int i = 0; i < CELL * CELL; i++) {
            visible += canvas[i].a > 0.5f ? 1 : 0;
        }
        const float want = (float)visible / (CELL * CELL);
        uint8_t* dst = data;
        for (int mip = 0; mip < NUM_MIPS; mip++) {
            const int s = CELL >> mip;
            if (mip > 0) {
                // in place, the result is always behind the next input
                for (int y = 0; y < s; y++) {
                    for (int x = 0; x < s; x++) {
                        const pixel_t* p = &canvas[2 * y * 2 * s + 2 * x];
                        const pixel_t* q[4] = { p, p + 1, p + 2 * s, p + 2 * s + 1 };
                        pixel_t sum = { 0 };
                        for (int i = 0; i < 4; i++) {
                            sum.r += 0.25f * q[i]->r;
                            sum.g += 0.25f * q[i]->g;
                            sum.b += 0.25f * q[i]->b;
                            sum.a += 0.25f * q[i]->a;
                        }
                        canvas[y * s + x] = sum;
                    }
                }
            }
            write_mip(dst, WIDTH >> mip, cell, canvas, s, mip > 0 ? alpha_scale(canvas, s, want) : 1.0f);
            dst += (size_t)(WIDTH >> mip) * (size_t)(HEIGHT >> mip) * 4;
        }
    }
    const sg_image img = sg_make_image(&(sg_image_desc){
        .width = WIDTH,
        .height = HEIGHT,
        .num_mipmaps = NUM_MIPS,
        .data = { data, size },
        .label = "foliage",
    });
    free(canvas);
    free(data);
    state.view = sg_make_view(&(sg_view_desc){ .texture.image = img, .label = "foliage" });
    state.smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .mipmap_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .max_anisotropy = 4,
        .label = "foliage-sampler",
    });
}

void foliage_bind(sg_bindings* bind, int view_slot, int sampler_slot) {
    bind->views[view_slot] = state.view;
    bind->samplers[sampler_slot] = state.smp;
}

vec2_t foliage_uv(foliage_cell_t cell, float u, float v) {
    const float x = (float)(cell % FOLIAGE_COLUMNS), y = (float)(cell / FOLIAGE_COLUMNS);
    u = mix(BORDER, 1.0f - BORDER, u);
    v = mix(BORDER, 1.0f - BORDER, 1.0f - v);
    return vec2((x + u) / FOLIAGE_COLUMNS, (y + v) / FOLIAGE_ROWS);
}
