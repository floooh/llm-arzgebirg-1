// LLM maintained
#include <stdlib.h>
#include "procgen/foliage.h"
#include "base/noise.h"
#include "base/rng.h"

#define CELL (256)
#define SIZE (FOLIAGE_COLUMNS * CELL)
#define NUM_MIPS (7)                // the last one has 4 pixels per cell
#define BORDER (3.0f / CELL)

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

typedef enum { LEAF_OVAL, LEAF_OAK, LEAF_HEART } leaf_shape_t;

static float leaf_width(leaf_shape_t shape, float t) {
    switch (shape) {
        case LEAF_OAK: return powf(sinf(VECMATH_PI * powf(t, 1.35f)), 0.7f) * (0.72f + 0.28f * cosf(t * 24.0f));
        case LEAF_HEART: return powf(1.0f - t, 0.75f) * powf(sat(t * 9.0f), 0.4f) * 1.15f;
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
static void needles(vec2_t a, vec2_t b, float len, float spread, int num, uint32_t dark, uint32_t light) {
    const float dir = atan2f(b.y - a.y, b.x - a.x);
    for (int i = 0; i < num; i++) {
        const float t = step01(i, num);
        const vec2_t p = vm_lerp(a, b, t);
        const float l = len * (1.0f - 0.45f * t) * rnd(0.8f, 1.15f);
        const float side = (i & 1) ? 1.0f : -1.0f;
        const vec3_t c = vary(dark, light);
        stroke(p, polar(p, dir + side * rnd(0.6f, 1.0f) * spread, l), 0.0042f, 0.0018f, vm_mul(c, 0.7f), c);
    }
}

static void paint_conifer(bool fir) {
    const uint32_t dark = fir ? 0x1E2F1E : 0x233318, light = fir ? 0x455C3D : 0x4D6231;
    const vec3_t twig = srgb_to_linear(0x5A4128);
    const vec2_t root = vec2(0.5f, 0.0f), tip = vec2(0.5f, 0.93f);
    const int num = fir ? 13 : 15;
    // the lower twigs are painted first
    for (int i = 0; i < num; i++) {
        const float t = step01(i, num);
        const float len =
            (fir ? 0.47f : 0.45f) * powf(1.0f - 0.86f * t, 0.8f) * smooth(-0.35f, 0.15f, t) * rnd(0.85f, 1.05f);
        for (int side = -1; side <= 1; side += 2) {
            const vec2_t p = vm_lerp(root, tip, t * 0.95f + 0.02f);
            const float angle = UP - (float)side * (fir ? 1.05f : 0.85f) + rnd(-0.08f, 0.08f);
            const vec2_t q = polar(p, angle, len);
            stroke(p, q, 0.006f, 0.002f, twig, twig);
            // smaller twigs on both sides
            const int subs = (int)(len * 14.0f);
            for (int k = 1; k <= subs; k++) {
                const float u = (float)k / (float)(subs + 1);
                const vec2_t r = vm_lerp(p, q, u);
                const vec2_t e = polar(r, angle + ((k & 1) ? 0.75f : -0.75f), len * 0.38f * (1.1f - u));
                needles(r, e, 0.030f, 1.0f, 26, dark, light);
            }
            needles(p, q, 0.034f, fir ? 1.25f : 0.95f, (int)(len * 190.0f), dark, light);
        }
    }
    needles(root, tip, 0.036f, 0.9f, 130, dark, light);
}

static void paint_leaves(leaf_shape_t shape, float size, float aspect, int num, uint32_t dark, uint32_t light) {
    const vec3_t twig = srgb_to_linear(0x4E3D2B);
    for (int i = 0; i < 7; i++) {
        const float a = UP + ((float)i - 3.0f) * 0.36f;
        stroke(vec2(0.5f, 0.02f), polar(vec2(0.5f, 0.08f), a, rnd(0.5f, 0.72f)), 0.008f, 0.002f, twig, twig);
    }
    for (int i = 0; i < num; i++) {
        // the first leaves are in the back and in the shadow
        const float t = step01(i, num);
        const float a = rnd(0.0f, 2.0f * VECMATH_PI), r = 0.40f * sqrtf(rnd(0.0f, 1.0f));
        const vec2_t p = vec2(0.5f + r * cosf(a), 0.52f + 1.05f * r * sinf(a));
        const float dir = atan2f(p.y - 0.15f, p.x - 0.5f) + rnd(-0.9f, 0.9f);
        const float len = size * rnd(0.75f, 1.15f);
        leaf(p, dir, len, len * aspect, shape, vm_mul(vary(dark, light), mix(0.45f, 1.05f, t)));
    }
}

static void paint_rowan(void) {
    paint_leaves(LEAF_OVAL, 0.085f, 0.36f, 420, 0x334721, 0x657A41);
    for (int k = 0; k < 6; k++) {
        const vec2_t c = vec2(rnd(0.22f, 0.78f), rnd(0.3f, 0.8f));
        for (int i = 0; i < 16; i++) {
            const vec2_t p = polar(c, rnd(0.0f, 6.28f), rnd(0.0f, 0.045f));
            stroke(p, p, 0.0095f, 0.0095f, vary(0xA8280F, 0xD8481C), vary(0xA8280F, 0xD8481C));
        }
    }
}

static void paint_apple(void) {
    paint_leaves(LEAF_OVAL, 0.095f, 0.55f, 330, 0x36492A, 0x70834E);
    for (int i = 0; i < 7; i++) {
        const vec2_t p = vec2(rnd(0.2f, 0.8f), rnd(0.25f, 0.8f));
        stroke(p, p, 0.022f, 0.022f, vary(0xB04020, 0xC0A040), vary(0xB04020, 0xC0A040));
    }
}

static void paint_fern(void) {
    for (int f = 0; f < 5; f++) {
        const float lean = ((float)f - 2.0f) * 0.36f + rnd(-0.06f, 0.06f);
        vec2_t p = vec2(0.5f, 0.0f);
        float a = UP - 0.35f * lean;
        const int num = 26;
        const float len = 0.88f - 0.10f * fabsf(lean);
        for (int i = 0; i < num; i++) {
            const float t = step01(i, num);
            const vec2_t q = polar(p, a, len / (float)num);
            const vec3_t c = vary(0x3E5928, 0x6D8847);
            stroke(p, q, 0.005f, 0.004f, c, c);
            const float l = 0.17f * sinf(VECMATH_PI * powf(sat(t * 0.92f + 0.08f), 0.75f));
            for (int side = -1; side <= 1; side += 2) {
                leaf(p, a + (float)side * 1.15f, l, 0.030f, LEAF_OVAL, c);
            }
            p = q;
            a -= lean * 0.085f;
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

static void paint_grass(int num, float min_len, float width, uint32_t dark, uint32_t light) {
    for (int i = 0; i < num; i++) {
        const float x = rnd(0.12f, 0.88f);
        blade(x, (x - 0.5f) * 1.2f + rnd(-0.7f, 0.7f), rnd(min_len, 0.95f), width * rnd(0.7f, 1.2f), vary(dark, light));
    }
}

static void paint_flowers(void) {
    paint_grass(70, 0.3f, 0.005f, 0x3D5228, 0x71844B);
    static const uint32_t colors[4] = { 0xE8E4D8, 0xE2B93A, 0x8C5AA0, 0xC8506A };
    for (int i = 0; i < 26; i++) {
        const vec2_t p = vec2(rnd(0.12f, 0.88f), rnd(0.45f, 0.92f));
        stroke(vec2(mix(p.x, 0.5f, 0.3f), 0.0f), p, 0.004f, 0.003f, srgb_to_linear(0x4A5F31), srgb_to_linear(0x576D39));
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
            vm_mul(oats ? vary(0xA89A58, 0xD2C688) : vary(0xA8864A, 0xD8B878), mix(0.30f, 0.62f, step01(i, 44)));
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
            vm_mul(vary(0x344C25, 0x6B7D40), mix(0.5f, 1.1f, t))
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
        case FOLIAGE_BEECH: paint_leaves(LEAF_OVAL, 0.135f, 0.62f, 250, 0x334C22, 0x728847); break;
        case FOLIAGE_OAK: paint_leaves(LEAF_OAK, 0.17f, 0.62f, 190, 0x314621, 0x677941); break;
        case FOLIAGE_LINDEN: paint_leaves(LEAF_HEART, 0.135f, 0.95f, 210, 0x3B5326, 0x788D4C); break;
        case FOLIAGE_ROWAN: paint_rowan(); break;
        case FOLIAGE_APPLE: paint_apple(); break;
        case FOLIAGE_HAZEL: paint_leaves(LEAF_HEART, 0.15f, 0.85f, 170, 0x384E25, 0x6E824A); break;
        case FOLIAGE_FERN: paint_fern(); break;
        case FOLIAGE_GRASS: paint_grass(120, 0.35f, 0.0062f, 0x405529, 0x7F8E55); break;
        case FOLIAGE_FLOWERS: paint_flowers(); break;
        case FOLIAGE_RYE: paint_grain(false); break;
        case FOLIAGE_OATS: paint_grain(true); break;
        case FOLIAGE_BLUEBERRY: paint_blueberry(); break;
        case FOLIAGE_SEDGE: paint_grass(90, 0.6f, 0.0075f, 0x3E5530, 0x708951); break;
        case FOLIAGE_DEAD: branch(vec2(0.5f, 0.0f), UP, 0.45f, 0.012f, 4); break;
        default: break;
    }
}

//=== texture ==================================================================
// scales alpha so that the same area is visible in all mip levels
static float alpha_scale(const pixel_t* p, int size, float want) {
    float lo = 0.25f, hi = 4.0f;
    for (int pass = 0; pass < 10; pass++) {
        const float mid = 0.5f * (lo + hi);
        int num = 0;
        for (int i = 0; i < size * size; i++) {
            num += p[i].a * mid > 0.5f ? 1 : 0;
        }
        if ((float)num / (float)(size * size) < want) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return 0.5f * (lo + hi);
}

static void write_mip(uint8_t* dst, int dst_size, int cell, const pixel_t* src, int size, float scale) {
    // the first row of the texture is the top, but the bottom of the cells is 0
    const int x0 = (cell % FOLIAGE_COLUMNS) * size, y0 = (cell / FOLIAGE_COLUMNS) * size;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            const pixel_t* p = &src[(size - 1 - y) * size + x];
            uint8_t* d = &dst[((y0 + y) * dst_size + x0 + x) * 4];
            d[0] = to_u8(powf(sat(p->r), 1.0f / 2.2f));
            d[1] = to_u8(powf(sat(p->g), 1.0f / 2.2f));
            d[2] = to_u8(powf(sat(p->b), 1.0f / 2.2f));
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
        size += (size_t)(SIZE >> i) * (size_t)(SIZE >> i) * 4;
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
            write_mip(dst, SIZE >> mip, cell, canvas, s, mip > 0 ? alpha_scale(canvas, s, want) : 1.0f);
            dst += (size_t)(SIZE >> mip) * (size_t)(SIZE >> mip) * 4;
        }
    }
    const sg_image img = sg_make_image(&(sg_image_desc){
        .width = SIZE,
        .height = SIZE,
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
    return vec2((x + u) / FOLIAGE_COLUMNS, (y + v) / FOLIAGE_COLUMNS);
}
