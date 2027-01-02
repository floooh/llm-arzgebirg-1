// LLM maintained
//
// On warm days, an insect flies past the listener now and then. One only hears it within a few meters, so it doesn't
// live at a fixed place like the animals in animals.c, but always comes by where the listener is. Some fly straight
// ahead, others go from flower to flower, and are silent while they sit there.
//
// The hum is the beat of the wings. It's never quite even, otherwise it sounds like a machine.
//
#include <string.h>
#include "sound/impl/hum.h"
#include "sound/impl/space.h"
#include "base/noise.h"
#include "base/rng.h"
#include "world/ground.h"
#include "world/heightmap.h"
#include "world/landcover.h"

#define SLOT (14.0f)            // in seconds, at most one insect comes in this time
#define MAX_LEGS (6)
#define NUM_OVERTONES (9)
#define LOUDNESS (0.030f)       // at a distance of 1 m
#define SPEED_OF_SOUND (340.0f)

// from one place to the next one
typedef struct {
    vec3_t from, to;
    float start, length;        // in seconds
} leg_t;

typedef struct { float pitch, brightness, loudness; } wings_t;

static const wings_t bumblebee = { .pitch = 158.0f, .brightness = 0.62f, .loudness = 1.0f };
static const wings_t fly = { .pitch = 205.0f, .brightness = 0.74f, .loudness = 0.6f };

static struct {
    float rate;
    int slot;
    wings_t wings;
    leg_t legs[MAX_LEGS];
    int num_legs;
    float last_dist;
    // for the samples
    float pitch, gain, left, right;             // targets
    float now_pitch, now_gain, now_left, now_right;
    float phase, wobble, flutter, factor, low;
    noise_t noise;
} state;

void hum_init(float rate) {
    memset(&state, 0, sizeof(state));
    state.rate = rate;
    state.slot = -1;
    state.noise.state = 31337;
}

// how likely one comes, 0 to 1
static float find_chance(const sound_frame_t* f) {
    const land_info_t land = landcover_info(f->eye.x, f->eye.z);
    const float height = f->eye.y - ground_height(f->eye.x, f->eye.z);
    const bool has_flowers = land.type == LAND_MEADOW || land.type == LAND_PASTURE || land.type == LAND_FALLOW
        || land.type == LAND_GARDEN || land.type == LAND_WILD || land.type == LAND_CLEARED || land.hedge > 0.3f;
    const float place = mix(has_flowers ? 0.45f : 0.2f, 0.15f, smooth(0.25f, 0.65f, land.forest));
    const float warm = smooth(8.5f, 11.0f, f->hour) * smooth(18.5f, 16.5f, f->hour);
    const float cold = smooth(700.0f, 1100.0f, heightmap_altitude(heightmap_sample(f->eye.x, f->eye.z)));
    return place * warm * (1.0f - 0.5f * cold) * (1.0f - 0.9f * f->weather * f->weather) * (1.0f - f->fog)
        * smooth(12.0f, 5.0f, height);
}

static vec3_t near_listener(const sound_frame_t* f, float angle, float dist, float height) {
    const float x = f->eye.x + dist * sinf(angle), z = f->eye.z - dist * cosf(angle);
    return vec3(x, ground_height(x, z) + height, z);
}

static void plan_flight(const sound_frame_t* f, rng_t* rng) {
    const bool is_bumblebee = rng_float(rng) < 0.6f;
    state.wings = is_bumblebee ? bumblebee : fly;
    state.wings.pitch *= exp2f(rng_range(rng, -0.15f, 0.15f));
    const float angle = rng_range(rng, 0.0f, TWO_PI), speed = rng_range(rng, 2.2f, 4.0f);
    float time = f->time + rng_range(rng, 0.0f, 0.3f * SLOT);
    if (!is_bumblebee || rng_float(rng) < 0.5f) {
        // in from one side and out on the other one, not exactly through the head
        const float side = (rng_float(rng) < 0.5f ? -1.0f : 1.0f) * rng_range(rng, 0.08f, 0.25f);
        const vec3_t from = near_listener(f, angle, 11.0f, rng_range(rng, 0.6f, 1.8f));
        const float away = angle + VECMATH_PI * (1.0f + side);
        const vec3_t to = near_listener(f, away, 11.0f, rng_range(rng, 0.6f, 2.2f));
        state.legs[0] = (leg_t){ from, to, time, vm_distance(from, to) / speed };
        state.num_legs = 1;
        return;
    }
    vec3_t from = near_listener(f, angle, 9.0f, 1.2f);
    float turn = angle;
    state.num_legs = 4 + rng_int(rng, MAX_LEGS - 3);
    for (int i = 0; i < state.num_legs; i++) {
        turn += rng_range(rng, -0.7f, 0.7f);
        const bool is_last = i == state.num_legs - 1;
        const vec3_t to = near_listener(f, turn, is_last ? 10.0f : rng_range(rng, 1.4f, 3.5f), is_last ? 1.5f : 0.4f);
        const float length = 0.35f + vm_distance(from, to) / (is_last || i == 0 ? speed : 1.2f);
        state.legs[i] = (leg_t){ from, to, time, length };
        time += length + rng_range(rng, 0.6f, 1.8f);
        from = to;
    }
}

static void fly_on(const sound_frame_t* f) {
    state.gain = 0.0f;
    for (int i = 0; i < state.num_legs; i++) {
        const leg_t* leg = &state.legs[i];
        const float t = (f->time - leg->start) / leg->length;
        if (t < 0.0f || t > 1.0f) {
            continue;
        }
        vec3_t pos = vm_lerp(leg->from, leg->to, state.num_legs > 1 ? smooth(0.0f, 1.0f, t) : t);
        // nobody flies exactly straight ahead
        pos.x += 0.35f * sinf(2.1f * f->time) * sinf(VECMATH_PI * t);
        pos.z += 0.35f * sinf(2.9f * f->time + 1.0f) * sinf(VECMATH_PI * t);
        const direction_t d = space_direction(f->eye, f->yaw, pos);
        const float dist = fmaxf(d.distance, 0.35f);
        const float ends = smooth(0.0f, 0.12f, t) * smooth(1.0f, 0.9f, t);
        state.gain = LOUDNESS * state.wings.loudness * ends * smooth(13.0f, 6.0f, dist) / dist;
        state.left = d.pan.left;
        state.right = d.pan.right;
        state.factor = lowpass_factor(0.5f * space_cutoff(&d), state.rate);
        // the Doppler effect, a camera which jumps isn't meant
        const float toward = vm_clamp(60.0f * (state.last_dist - dist), -12.0f, 12.0f);
        // it starts and lands with slower wings
        const float effort = 1.0f + 0.07f * noise2(1.3f * f->time, 0.5f, 950);
        state.pitch = state.wings.pitch * effort * (1.0f + toward / SPEED_OF_SOUND) * mix(0.82f, 1.0f, ends);
        state.last_dist = dist;
    }
}

void hum_update(const sound_frame_t* f) {
    const int slot = (int)floorf(f->time / SLOT);
    const leg_t* last = &state.legs[state.num_legs > 0 ? state.num_legs - 1 : 0];
    const bool is_busy = state.num_legs > 0 && f->time < last->start + last->length;
    if (slot != state.slot && !is_busy) {
        state.slot = slot;
        state.num_legs = 0;
        rng_t rng = rng_init(hash2(slot, 815));
        if (rng_float(&rng) < find_chance(f)) {
            plan_flight(f, &rng);
        }
    }
    fly_on(f);
}

void hum_render(block_t* block) {
    if (state.gain <= 0.0f && state.now_gain < 1e-6f) {
        state.now_pitch = state.pitch;
        state.now_left = state.left;
        state.now_right = state.right;
        state.now_gain = 0.0f;
        return;
    }
    // about 20 changes in a second
    state.wobble += 0.12f * (noise_next(&state.noise) - state.wobble);
    state.flutter += 0.25f * (noise_next(&state.noise) - state.flutter);
    const float gain = state.gain * (1.0f + 0.9f * state.flutter), step = 1.0f / (float)BLOCK_SIZE;
    const float gain_step = 0.06f * (gain - state.now_gain) * step;
    const float left_step = 0.06f * (state.left - state.now_left) * step;
    const float right_step = 0.06f * (state.right - state.now_right) * step;
    state.now_pitch += 0.06f * (state.pitch - state.now_pitch);
    const float freq = state.now_pitch * (1.0f + 0.10f * state.wobble) / state.rate;
    float overtones[NUM_OVERTONES], volume = 1.0f;
    for (int i = 0; i < NUM_OVERTONES; i++) {
        // the body is too small for the lowest tone
        overtones[i] = i == 0 ? 0.55f : volume;
        volume *= state.wings.brightness;
    }
    for (int i = 0; i < BLOCK_SIZE; i++) {
        state.phase += freq;
        state.phase -= floorf(state.phase);
        float y = 0.0f;
        for (int k = 0; k < NUM_OVERTONES; k++) {
            y += overtones[k] * fast_sin(state.phase * (float)(k + 1) + 0.37f * (float)(k * k));
        }
        y *= 1.0f + 0.25f * noise_next(&state.noise);
        state.low += state.factor * (y - state.low);
        state.now_gain += gain_step;
        state.now_left += left_step;
        state.now_right += right_step;
        block->left[i] += state.now_gain * state.now_left * state.low;
        block->right[i] += state.now_gain * state.now_right * state.low;
    }
}
