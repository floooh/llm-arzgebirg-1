// LLM maintained
// Scattering of the sunlight in the air, like in "A Scalable and Production Ready Sky and Atmosphere Rendering
// Technique" (Sebastien Hillaire, 2020), but on the CPU. All distances are in kilometers.
#include "sky/impl/atmosphere.h"

#define W ATMOSPHERE_WIDTH
#define H ATMOSPHERE_HEIGHT
#define GROUND (6371.0f)            // radius of the earth
#define TOP (GROUND + 100.0f)
#define EYE_HEIGHT (0.6f)
#define SUN_LIGHT (17.0f)
#define MIE_G (0.78f)               // how much of the light goes straight ahead
#define VIEW_STEPS (20)
// table of the light which was scattered more than once
#define MULTI_X (24)
#define MULTI_Y (8)
#define MULTI_STEPS (ATMOSPHERE_STEPS - H)
#define MULTI_PART (MULTI_X * MULTI_Y / MULTI_STEPS)     // a pixel is much more work than one of the sky
#define MULTI_DIRS (32)
// table of the way through the air to the sun
#define DEPTH_X (128)
#define DEPTH_Y (48)

// the parts of the air: molecules, haze, ozone
static const vec3_t rayleigh = { 0.005802f, 0.013558f, 0.033100f };
static const vec3_t ozone = { 0.000650f, 0.001881f, 0.000085f };
#define MIE_SCATTER (0.0060f)
#define MIE_ABSORB (0.0007f)

static struct {
    bool valid;
    float haze;
    bool new_haze;
    vec3_t sun;
    vec3_t sum, side, up;               // of all pixels
    float total;
    vec3_t depth[DEPTH_X * DEPTH_Y];    // x: molecules, y: haze, z: ozone
    vec3_t multi[MULTI_X * MULTI_Y];
    vec3_t pixels[W * H];
} state;

typedef struct { float height, up; } ray_t;     // up: cosine of the angle to the vertical axis

static vec3_t exp3(vec3_t v) {
    return vec3(expf(v.x), expf(v.y), expf(v.z));
}

static vec3_t density(float height) {
    return vec3(expf(-height / 8.0f), expf(-height / 1.2f), fmaxf(0.0f, 1.0f - fabsf(height - 25.0f) / 15.0f));
}

// after a distance along a ray
static ray_t advance(ray_t ray, float dist) {
    const float r = GROUND + ray.height;
    const float r2 = sqrtf(r * r + dist * dist + 2.0f * r * dist * ray.up);
    return (ray_t){ r2 - GROUND, (r * ray.up + dist) / r2 };
}

static float distance_to(ray_t ray, float radius, float side) {
    const float r = GROUND + ray.height, b = r * ray.up;
    const float d = b * b - r * r + radius * radius;
    return d < 0.0f ? -1.0f : -b + side * sqrtf(d);
}

static vec3_t extinction(vec3_t amount) {
    const float mie = (MIE_SCATTER + MIE_ABSORB) * state.haze * amount.y;
    return vm_add(vm_add(vm_mul(rayleigh, amount.x), vm_mul(ozone, amount.z)), vec3(mie, mie, mie));
}

// The table has more samples close to the horizon. The sun can be a bit below it.
static float depth_up(float t) {
    const float s = 2.0f * t - 1.0f;
    return s * fabsf(s);
}

static void init_depth(void) {
    for (int y = 0; y < DEPTH_Y; y++) {
        const float t = step01(y, DEPTH_Y);
        for (int x = 0; x < DEPTH_X; x++) {
            const ray_t ray = { 100.0f * t * t, depth_up(step01(x, DEPTH_X)) };
            vec3_t sum = { 0 };
            const float end = distance_to(ray, TOP, 1.0f);
            const float hit = ray.up < 0.0f ? distance_to(ray, GROUND, -1.0f) : -1.0f;
            enum { STEPS = 48 };
            for (int i = 0; i < STEPS && end > 0.0f; i++) {
                const float a = (float)i / STEPS, b = (float)(i + 1) / STEPS;
                const float from = end * a * a, to = end * b * b;
                const ray_t p = advance(ray, 0.5f * (from + to));
                sum = mad3(sum, density(fmaxf(p.height, 0.0f)), to - from);
            }
            // behind the ground, with a smooth transition
            state.depth[y * DEPTH_X + x] = hit > 0.0f ? vm_add(sum, vec3(0.0f, 1000.0f, 0.0f)) : sum;
        }
    }
}

static vec3_t sample_table(const vec3_t* table, int w, int h, float u, float v) {
    const float fx = sat(u) * (float)(w - 1), fy = sat(v) * (float)(h - 1);
    const int x = clampi((int)fx, 0, w - 2), y = clampi((int)fy, 0, h - 2);
    const vec3_t* p = &table[y * w + x];
    const float tx = fx - (float)x, ty = fy - (float)y;
    return vm_lerp(vm_lerp(p[0], p[1], tx), vm_lerp(p[w], p[w + 1], tx), ty);
}

// how much of the sunlight arrives
static vec3_t sunlight(ray_t to_sun) {
    const float u = 0.5f + 0.5f * (to_sun.up < 0.0f ? -1.0f : 1.0f) * sqrtf(fabsf(to_sun.up));
    const vec3_t d = sample_table(state.depth, DEPTH_X, DEPTH_Y, u, sqrtf(sat(to_sun.height / 100.0f)));
    return exp3(vm_mul(extinction(d), -1.0f));
}

typedef struct { vec3_t light, factor; } march_t;

// Follows a view ray. 'multi': with the light which was scattered more than once, needs state.multi
static march_t march(ray_t ray, vec3_t dir, vec3_t sun, int steps, bool multi) {
    march_t res = { 0 };
    const float hit = ray.up < 0.0f ? distance_to(ray, GROUND, -1.0f) : -1.0f;
    const float end = hit > 0.0f ? hit : distance_to(ray, TOP, 1.0f);
    const float c = vm_dot(dir, sun);
    const float phase_r = 3.0f / (16.0f * VECMATH_PI) * (1.0f + c * c);
    const float g = MIE_G, k = 1.0f + g * g - 2.0f * g * c;
    const float phase_m = (1.0f - g * g) / (4.0f * VECMATH_PI * k * sqrtf(k));
    const float phase_all = 1.0f / (4.0f * VECMATH_PI);
    vec3_t through = vec3(1, 1, 1);
    for (int i = 0; i < steps; i++) {
        const float a = (float)i / (float)steps, b = (float)(i + 1) / (float)steps;
        const float from = end * a * a, to = end * b * b, dist = 0.5f * (from + to);
        const float r = GROUND + ray.height;
        const vec3_t pos = vec3(dir.x * dist, r + dir.y * dist, dir.z * dist);
        const float len = vm_length(pos), height = fmaxf(len - GROUND, 0.0f);
        const ray_t to_sun = { height, vm_dot(pos, sun) / len };
        const vec3_t amount = density(height), ext = extinction(amount);
        const vec3_t sr = vm_mul(rayleigh, amount.x);
        const float sm = MIE_SCATTER * state.haze * amount.y;
        const vec3_t scatter = vm_add(sr, vec3(sm, sm, sm));
        const vec3_t trans = exp3(vm_mul(ext, from - to));
        // light which is added in this step, minus what is lost on the way through it
        const vec3_t lost = vm_div(vm_sub(vec3(1, 1, 1), trans), vm_max(ext, vec3(1e-7f, 1e-7f, 1e-7f)));
        const vec3_t weight = vm_mul(through, lost);
        const vec3_t light = sunlight(to_sun);
        vec3_t in;
        if (multi) {
            in = vm_mul(light, vm_add(vm_mul(sr, phase_r), vec3(sm * phase_m, sm * phase_m, sm * phase_m)));
            const float u = 0.5f + 0.5f * to_sun.up, v = sqrtf(sat(height / 40.0f));
            in = vm_add(in, vm_mul(scatter, sample_table(state.multi, MULTI_X, MULTI_Y, u, v)));
        } else {
            in = vm_mul(vm_mul(light, scatter), phase_all);
            res.factor = vm_add(res.factor, vm_mul(weight, scatter));
        }
        res.light = vm_add(res.light, vm_mul(weight, in));
        through = vm_mul(through, trans);
    }
    if (hit > 0.0f) {
        const float up = fmaxf(sun.y, 0.0f);
        const vec3_t ground = vm_mul(sunlight((ray_t){ 0.0f, sun.y }), 0.10f / VECMATH_PI * up);
        res.light = vm_add(res.light, vm_mul(through, ground));
    }
    return res;
}

static void init_multi(int step) {
    for (int k = step * MULTI_PART; k < (step + 1) * MULTI_PART; k++) {
        const float t = step01(k / MULTI_X, MULTI_Y), up = 2.0f * step01(k % MULTI_X, MULTI_X) - 1.0f;
        const vec3_t sun = vec3(sqrtf(fmaxf(1.0f - up * up, 0.0f)), up, 0.0f);
        vec3_t light = { 0 }, factor = { 0 };
        for (int i = 0; i < MULTI_DIRS; i++) {
            // evenly spread over a sphere
            const float dy = 1.0f - 2.0f * ((float)i + 0.5f) / MULTI_DIRS, r = sqrtf(1.0f - dy * dy);
            const float a = 2.399963f * (float)i;
            const vec3_t dir = vec3(r * cosf(a), dy, r * sinf(a));
            const march_t m = march((ray_t){ 40.0f * t * t + 0.01f, dy }, dir, sun, 16, false);
            light = mad3(light, m.light, 1.0f / MULTI_DIRS);
            factor = mad3(factor, m.factor, 1.0f / MULTI_DIRS);
        }
        // the light can be scattered again and again, this is the sum of the series
        const vec3_t rest = vm_sub(vec3(1, 1, 1), vm_min(factor, vec3(0.95f, 0.95f, 0.95f)));
        state.multi[k] = vm_div(light, rest);
    }
}

static void draw_row(int y) {
    const vec3_t sun = state.sun;
    const float len = sqrtf(sun.x * sun.x + sun.z * sun.z);
    const vec3_t local = vec3(len, sun.y, 0.0f);
    const float v = ((float)y + 0.5f) / H, up_y = v * v, flat = sqrtf(1.0f - up_y * up_y);
    for (int x = 0; x < W; x++) {
        const float u = ((float)x + 0.5f) / W, half = u * u, ca = 1.0f - 2.0f * half * half;
        const vec3_t dir = vec3(flat * ca, up_y, flat * sqrtf(1.0f - ca * ca));
        const vec3_t c = vm_mul(march((ray_t){ EYE_HEIGHT, dir.y }, dir, local, VIEW_STEPS, true).light, SUN_LIGHT);
        state.pixels[y * W + x] = c;
        const float area = u * v / sqrtf(1.0f - half * half);
        state.total += area;
        state.sum = mad3(state.sum, c, area);
        state.side = mad3(state.side, c, area * dir.x);
        state.up = mad3(state.up, c, area * dir.y);
    }
}

void atmosphere_begin(vec3_t sun, float haze) {
    if (!state.valid) {
        init_depth();
    }
    state.new_haze = !state.valid || fabsf(state.haze - haze) > 0.01f;
    state.haze = state.new_haze ? haze : state.haze;
    state.valid = true;
    state.sun = sun;
    state.sum = state.side = state.up = vec3(0.0f, 0.0f, 0.0f);
    state.total = 0.0f;
}

void atmosphere_step(int step) {
    if (step >= MULTI_STEPS) {
        draw_row(step - MULTI_STEPS);
    } else if (state.new_haze) {
        init_multi(step);
    }
}

atmosphere_t atmosphere_result(void) {
    const vec3_t sun = state.sun;
    const float len = sqrtf(sun.x * sun.x + sun.z * sun.z), sx = sun.x / len, sz = sun.z / len;
    atmosphere_t res = {
        .sun = vm_mul(sunlight((ray_t){ EYE_HEIGHT, sun.y }), SUN_LIGHT / VECMATH_PI),
        .sky = vm_mul(state.sum, 1.0f / state.total),
    };
    // light which comes back from grass and forest
    const vec3_t albedo = vec3(0.075f, 0.080f, 0.038f);
    const vec3_t ground = vm_mul(albedo, vm_add(vm_mul(res.sun, fmaxf(sun.y, 0.0f)), res.sky));
    // Spherical harmonics with 4 coefficients, half of the sphere is the ground. A surface gets the light from all
    // directions in front of it, that's where the 2/3 come from.
    const vec3_t s = vm_mul(state.side, 1.0f / state.total), t = vm_mul(state.up, 1.0f / state.total);
    res.ambient[0] = vm_mul(vm_add(res.sky, ground), 0.5f);
    res.ambient[1] = vm_mul(s, sx);
    res.ambient[2] = vm_sub(t, vm_mul(ground, 0.5f));
    res.ambient[3] = vm_mul(s, sz);
    return res;
}

const vec3_t* atmosphere_pixels(void) {
    return state.pixels;
}
