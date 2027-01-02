// LLM maintained
//
// Moving air is only loud where it hits something, so one hears the plants and not the wind itself. The surroundings
// are eight patches, near and far ones in turns. Each has its own gusts, and they travel with the wind: one hears a
// gust coming through the forest, passing by and leaving again. In between it's almost silent.
//
// - needles sigh: air which flows around a thin needle makes a tone, which gets higher with the speed. Many different
//   needles together are a soft noise with a pitch.
// - leaves and grass rustle: each leaf which hits another one makes a short noise. There are always so many that they
//   can't be told apart, but the sum is a bit rough. Single ones sound like a fire.
// - without plants, there's only a soft whoosh around the ears in strong gusts.
//
#include <string.h>
#include "sound/impl/wind.h"
#include "sound/impl/space.h"
#include "base/noise.h"
#include "world/ground.h"
#include "world/landcover.h"

#define WIND_X (0.83f)          // the same as in render.h
#define WIND_Y (0.55f)
#define LOOK_INTERVAL (0.25f)   // in seconds, between two looks at the surroundings
#define NUM_PATCHES (8)
#define NUM_POINTS (3)          // where to look for plants in each patch
#define SILENT (1e-6f)

typedef enum { PLANT_NEEDLES, PLANT_LEAVES, PLANT_GRASS, NUM_PLANTS } plant_t;

// Many short noises, one for each leaf which hits another one.
typedef struct {
    noise_t rng;
    float level, soft;
} rustle_t;

typedef struct {
    float chance;               // for a new one in each sample
    float fade, attack;         // how fast each one ends and starts
    float gain;
} rustle_params_t;

typedef struct {
    noise_t noise;
    float around[NUM_PLANTS];   // how much of it is there
    float strength;             // of the wind, about 0 to 2
    stereo_t pan, pan_target;
    float gains[NUM_PLANTS];
    rustle_t leaves, grass;
    filter_t sigh, sigh_low, leaf, leaf_low, blade, blade_low;
} patch_t;

typedef struct {
    noise_t noise;
    float strength, gain;
    filter_t whoosh, whoosh_low;
} ear_t;

static struct {
    float rate;
    float last_look;
    bool started;
    float open;                 // how much of the wind reaches the listener
    patch_t patches[NUM_PATCHES];
    ear_t ears[2];
} state;

void wind_init(float rate) {
    memset(&state, 0, sizeof(state));
    state.rate = rate;
    for (int i = 0; i < NUM_PATCHES; i++) {
        patch_t* p = &state.patches[i];
        p->noise.state = hash2(i, 1);
        p->leaves.rng.state = hash2(i, 2);
        p->grass.rng.state = hash2(i, 3);
    }
    state.ears[0].noise.state = hash2(0, 4);
    state.ears[1].noise.state = hash2(1, 4);
}

//=== surroundings =============================================================
static bool is_far(int patch) {
    return (patch & 1) != 0;
}

// The patches don't turn with the listener.
static vec3_t patch_pos(const sound_frame_t* f, int patch, float dist) {
    const float a = step_angle(patch, NUM_PATCHES);
    return vec3(f->eye.x + dist * sinf(a), f->eye.y, f->eye.z - dist * cosf(a));
}

static void look_around(const sound_frame_t* f) {
    const float ground = ground_height(f->eye.x, f->eye.z), height = fmaxf(f->eye.y - ground, 0.0f);
    float shelter = 0.0f;
    for (int i = 0; i < NUM_PATCHES; i++) {
        float around[NUM_PLANTS] = { 0 };
        for (int k = 0; k < NUM_POINTS; k++) {
            const float dist = is_far(i) ? 32.0f + 26.0f * (float)k : 4.0f + 7.0f * (float)k;
            const vec3_t pos = patch_pos(f, i, dist);
            const land_info_t land = landcover_info(pos.x, pos.z);
            const float trees = smooth(0.2f, 0.65f, land.forest) * smooth(3.0f, 14.0f, land.canopy);
            const float needles = landcover_conifers(pos.x, pos.z, ground);
            // bushes have small crowns
            const float bush = 0.35f * land.hedge;
            // from above, one hears only the tops of the trees
            const float above = fmaxf(height - land.canopy, 0.0f) / 30.0f, near = 1.0f / (1.0f + above * above);
            const bool has_grass = land.type <= LAND_OATS || land.type == LAND_FALLOW || land.type == LAND_CLEARED;
            const float grass = (has_grass ? 0.25f : 0.05f) + 0.55f * sat(landcover_crop_height(pos.x, pos.z));
            around[PLANT_NEEDLES] += trees * needles * near;
            around[PLANT_LEAVES] += fmaxf(trees * (1.0f - needles), bush) * near;
            // too soft to be heard from far away
            around[PLANT_GRASS] += is_far(i) ? 0.0f : (1.0f - trees) * grass / (1.0f + 0.15f * height * height);
            shelter += is_far(i) ? 0.0f : 2.0f * trees * near / (float)(NUM_PATCHES * NUM_POINTS);
        }
        for (int k = 0; k < NUM_PLANTS; k++) {
            const float target = around[k] / (float)NUM_POINTS;
            float* now = &state.patches[i].around[k];
            *now = state.started ? mix(*now, target, 0.35f) : target;
        }
    }
    // trees stop the wind, and it's stronger high above the ground
    state.open = (1.0f - 0.85f * sat(shelter)) * (1.0f + 1.2f * smooth(5.0f, 120.0f, height));
}

// 0 to 1. Gusts are islands of fast air, which move with the wind.
static float gust(const sound_frame_t* f, float x, float z) {
    const float along = x * WIND_X + z * WIND_Y, across = z * WIND_X - x * WIND_Y;
    const float island = smooth(-0.20f, 0.75f, noise2(along * 0.012f - f->time * 0.13f, across * 0.016f, 901));
    // for some time there are none at all
    const float lull = smooth(-0.45f, 0.30f, noise2(f->time * 0.045f, 0.5f, 902));
    // the plants in the picture move with this wave, see wind_offset() in common.glsl
    const float wave = 0.5f + 0.5f * sinf(along * 0.045f - f->time * 0.9f);
    return (0.14f + 0.86f * island * mix(0.35f, 1.0f, lull)) * mix(0.8f, 1.0f, wave);
}

// The air in a gust is never even, large whirls are slow and strong, small ones are fast and weak.
static float turbulence(float time, int seed) {
    float sum = 0.0f, freq = 0.35f, amp = 0.42f;
    for (int i = 0; i < 3; i++) {
        sum += amp * noise2(time * freq, 0.5f, seed + 16 * i);
        freq *= 2.1f;
        amp *= 0.5f;
    }
    return expf(sum);
}

void wind_update(const sound_frame_t* f) {
    if (!state.started || fabsf(f->time - state.last_look) > LOOK_INTERVAL) {
        look_around(f);
        state.last_look = f->time;
    }
    // the first factor is the same as in render.c
    const float wind = (0.8f + 1.1f * f->weather) * f->wind;
    for (int i = 0; i < NUM_PATCHES; i++) {
        patch_t* p = &state.patches[i];
        const vec3_t pos = patch_pos(f, i, is_far(i) ? 45.0f : 10.0f);
        p->strength = wind * gust(f, pos.x, pos.z) * turbulence(f->time, 910 + i);
        p->pan_target = space_direction(f->eye, f->yaw, pos).pan;
        if (!state.started) {
            p->pan = p->pan_target;
        }
    }
    for (int i = 0; i < 2; i++) {
        state.ears[i].strength = state.open * wind * gust(f, f->eye.x, f->eye.z) * turbulence(f->time, 920 + i);
    }
    state.started = true;
}

//=== samples ==================================================================
// 'num': in a second, 'length': of each one in seconds. The average of the sum is 1.
static rustle_params_t rustle_params(float num, float length, float rate) {
    return (rustle_params_t){
        .chance = num / rate,
        .fade = expf(-1.0f / (length * rate)),
        .attack = 1.0f / (0.2f * length * rate),
        .gain = 3.0f / (num * length),
    };
}

static inline float rustle_next(rustle_t* r, const rustle_params_t* p) {
    const float x = 0.5f + 0.5f * noise_next(&r->rng);
    r->level *= p->fade;
    if (x < p->chance) {
        // most are soft, only a few are loud
        const float size = x / p->chance;
        r->level += size * size * p->gain;
    }
    r->soft += p->attack * (r->level - r->soft);
    return r->soft;
}

static void render_patch(patch_t* p, bool far, block_t* block) {
    const float s = fminf(p->strength, 3.0f), rate = state.rate;
    // the volume of noise from moving air rises fast with its speed. Leaves need some wind until they move at all
    const float moving = smooth(0.05f, 0.9f, s) * sqrtf(s);
    const float targets[NUM_PLANTS] = {
        [PLANT_NEEDLES] = (far ? 0.016f : 0.020f) * s * sqrtf(s) * p->around[PLANT_NEEDLES],
        [PLANT_LEAVES] = (far ? 0.014f : 0.020f) * moving * p->around[PLANT_LEAVES],
        [PLANT_GRASS] = 0.012f * moving * p->around[PLANT_GRASS],
    };
    float gains[NUM_PLANTS], steps[NUM_PLANTS];
    bool silent = true;
    for (int k = 0; k < NUM_PLANTS; k++) {
        gains[k] = p->gains[k];
        p->gains[k] = flush(gains[k] + 0.015f * (targets[k] - gains[k]));
        steps[k] = (p->gains[k] - gains[k]) / (float)BLOCK_SIZE;
        silent = silent && p->gains[k] < SILENT;
    }
    const stereo_t pan = p->pan;
    p->pan.left += 0.04f * (p->pan_target.left - pan.left);
    p->pan.right += 0.04f * (p->pan_target.right - pan.right);
    if (silent) {
        return;
    }
    const float left_step = (p->pan.left - pan.left) / (float)BLOCK_SIZE;
    const float right_step = (p->pan.right - pan.right) / (float)BLOCK_SIZE;
    const bool has_needles = p->gains[PLANT_NEEDLES] > SILENT, has_leaves = p->gains[PLANT_LEAVES] > SILENT;
    const bool has_grass = p->gains[PLANT_GRASS] > SILENT;
    // the way through the forest swallows the high tones
    const float dull = far ? 0.55f : 1.0f;
    const filter_params_t sigh = filter_params(380.0f + 620.0f * s, 0.8f, rate);
    const filter_params_t sigh_low = filter_params((1100.0f + 1500.0f * s) * dull, 0.6f, rate);
    const filter_params_t leaf = filter_params((2600.0f + 500.0f * s) * dull, 0.55f, rate);
    const filter_params_t leaf_low = filter_params(7000.0f * dull, 0.6f, rate);
    const filter_params_t blade = filter_params(3100.0f + 700.0f * s, 0.6f, rate);
    const filter_params_t blade_low = filter_params(5500.0f, 0.6f, rate);
    const rustle_params_t leaf_hits = rustle_params(1200.0f + 1500.0f * s, 0.016f, rate);
    const rustle_params_t blade_hits = rustle_params(700.0f + 700.0f * s, 0.025f, rate);
    for (int i = 0; i < BLOCK_SIZE; i++) {
        const float x = noise_next(&p->noise), t = (float)i;
        float y = 0.0f;
        if (has_needles) {
            const float tone = filter_next(&p->sigh, &sigh, x).band;
            y += (gains[PLANT_NEEDLES] + t * steps[PLANT_NEEDLES]) * 3.0f
                * filter_next(&p->sigh_low, &sigh_low, tone).low;
        }
        if (has_leaves) {
            const float hits = x * rustle_next(&p->leaves, &leaf_hits);
            const float band = filter_next(&p->leaf, &leaf, hits).band;
            y += (gains[PLANT_LEAVES] + t * steps[PLANT_LEAVES]) * filter_next(&p->leaf_low, &leaf_low, band).low;
        }
        if (has_grass) {
            const float hits = x * rustle_next(&p->grass, &blade_hits);
            const float band = filter_next(&p->blade, &blade, hits).band;
            y += (gains[PLANT_GRASS] + t * steps[PLANT_GRASS]) * filter_next(&p->blade_low, &blade_low, band).low;
        }
        block->left[i] += y * (pan.left + t * left_step);
        block->right[i] += y * (pan.right + t * right_step);
    }
}

static void render_ear(ear_t* ear, float* out) {
    const float s = fminf(ear->strength, 3.0f), rate = state.rate, before = ear->gain;
    ear->gain = flush(before + 0.03f * (0.006f * s * s - before));
    const float step = (ear->gain - before) / (float)BLOCK_SIZE;
    const filter_params_t whoosh = filter_params(220.0f + 200.0f * s, 0.7f, rate);
    const filter_params_t whoosh_low = filter_params(500.0f + 500.0f * s, 0.6f, rate);
    for (int i = 0; i < BLOCK_SIZE; i++) {
        const float band = filter_next(&ear->whoosh, &whoosh, noise_next(&ear->noise)).band;
        out[i] += (before + (float)i * step) * 3.0f * filter_next(&ear->whoosh_low, &whoosh_low, band).low;
    }
}

void wind_render(block_t* block) {
    for (int i = 0; i < NUM_PATCHES; i++) {
        render_patch(&state.patches[i], is_far(i), block);
    }
    render_ear(&state.ears[0], block->left);
    render_ear(&state.ears[1], block->right);
}
