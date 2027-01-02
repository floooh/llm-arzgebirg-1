// LLM maintained
//
// The sound of water comes from bubbles. Each one rings like a small bell, the larger the lower (Minnaert 1933), and
// its tone rises when it comes closer to the surface. In a small stream one hears single bubbles, this is the gurgling.
// Most of it is a murmur, in which each part of the spectrum gets louder and softer on its own, several times a second.
// Single bubbles are short and have random pitches. Sometimes there's a large one which goes "gluck".
// The loudness of each band and how much it changes are from recordings of real brooks, see docs/spec/sound.md.
// In a river there are so many of them that only noise is left. The formulas for the bubbles are from K. van den Doel,
// "Physically Based Models for Liquid Sounds" (2005).
//
// How loud each part of a stream is follows from the power of the falling water: its amount, which depends on the
// catchment area, and how deep it falls. So steep parts are louder, and a weir is very loud, without any special case.
//
#include <string.h>
#include "sound/impl/brook.h"
#include "sound/impl/space.h"
#include "base/rng.h"
#include "world/streams.h"

#define RANGE (260.0f)
#define INTERVAL (0.1f)         // in seconds, between two looks at the streams
#define LOUDNESS (0.17f)        // of a part with the power 1 at a distance of 1 m
#define BUBBLE_LOUDNESS (0.085f)
#define RUSH_LOUDNESS (0.075f)  // the same for the noise of a river, which would drown out everything else
// in meters: grass and bushes swallow a part of the sound on its way, and a small stream flows in a ditch
#define LOSS_RIVER (60.0f)
#define LOSS_BROOK (16.0f)
#define LOSS_BUBBLES (14.0f)    // and this for single bubbles
#define MIN_SLOPE (0.004f)      // there are always some stones in the way
#define MAX_PARTS (512)
#define MAX_BUBBLES (160)
#define BUBBLES_PER_SECOND (220.0f)   // at a normal speed
#define GLUCKS_PER_SECOND (1.6f)
#define NUM_MURMUR (7)          // bands
#define NUM_BANDS (3)
#define SILENT (1e-6f)

// a part of a stream which has bubbles
typedef struct {
    float energy;
    direction_t direction;
    float width;
} part_t;

typedef struct {
    float phase, pitch, rise;   // pitch in periods per sample
    float gain, decay;
    stereo_t pan;
} bubble_t;

typedef struct {
    noise_t noise;
    filter_t bands[NUM_BANDS], murmur[NUM_MURMUR], air;
    float rush, rush_target, trickle, trickle_target;
    float waves[NUM_BANDS];     // the volume of the bands changes all the time
} ear_t;

static struct {
    float rate, last;
    bool started;
    part_t parts[MAX_PARTS];
    int num_parts;
    float energy;               // of all parts
    float cutoff;
    float speed, speed_target;  // 0: the water flows calmly, 1: it falls over stones
    ear_t ears[2];
    bubble_t bubbles[MAX_BUBBLES];
    float murmur[NUM_MURMUR];   // the volume of the bands
    float murmur_wave[NUM_MURMUR];
    noise_t waves;
    rng_t rng;
} state;

void brook_init(float rate) {
    state.rate = rate;
    state.started = false;
    state.rng = rng_init(4711);
    state.waves.state = 99;
    state.ears[0].noise.state = 0x1234567;
    state.ears[1].noise.state = 0x89ABCDE;
}

//=== surroundings =============================================================
// in cubic meters per second, the reverse of stream_width() in streams.c
static float water_amount(float width) {
    const float area = width < 5.85f
        ? powf(fmaxf(width - 0.8f, 0.05f) / 0.58f, 1.0f / 0.65f) : 28.0f * powf(width / 5.85f, 1.0f / 0.42f);
    return 0.012f * area;
}

static void look_around(const sound_frame_t* f) {
    const stream_point_t* points = streams_points();
    float rush[2] = { 0 }, trickle[2] = { 0 }, distance = 0.0f, total = 0.0f, speed = 0.0f;
    state.num_parts = 0;
    state.energy = 0.0f;
    for (int i = 0; i < streams_num(); i++) {
        const stream_t* stream = streams_get(i);
        for (int k = stream->first; k < stream->first + stream->num - 1; k++) {
            const stream_point_t *a = &points[k], *b = &points[k + 1];
            if (fabsf(a->pos.x - f->eye.x) > RANGE || fabsf(a->pos.y - f->eye.z) > RANGE) {
                continue;
            }
            const float length = vm_distance(a->pos, b->pos), width = 0.5f * (a->width + b->width);
            const float fall = fmaxf(b->level - a->level, 0.0f);
            const float power = 9.81f * water_amount(width) * (fall + MIN_SLOPE * length);
            const vec3_t pos = vec3(
                0.5f * (a->pos.x + b->pos.x), 0.5f * (a->level + b->level), 0.5f * (a->pos.y + b->pos.y)
            );
            const direction_t d = space_direction(f->eye, f->yaw, pos);
            // the sound comes from the whole width
            const float spread = 0.5f * width, dist2 = d.distance * d.distance + spread * spread + 0.5f;
            const float large = smooth(1.8f, 7.5f, width);
            const float loss = expf(-d.distance / mix(LOSS_BROOK, LOSS_RIVER, large));
            const float energy = power / dist2 * loss * smooth(RANGE, 0.6f * RANGE, d.distance);
            rush[0] += energy * large * d.pan.left * d.pan.left;
            rush[1] += energy * large * d.pan.right * d.pan.right;
            trickle[0] += energy * (1.0f - large) * d.pan.left * d.pan.left;
            trickle[1] += energy * (1.0f - large) * d.pan.right * d.pan.right;
            distance += energy * d.distance;
            speed += energy * smooth(0.01f, 0.16f, fall / fmaxf(length, 0.1f));
            total += energy;
            if (state.num_parts < MAX_PARTS && energy > 1e-7f) {
                const float bubbles = energy * mix(1.0f, 0.12f, large) * expf(-d.distance / LOSS_BUBBLES);
                state.parts[state.num_parts++] = (part_t){ .energy = bubbles, .direction = d, .width = width };
                state.energy += bubbles;
            }
        }
    }
    for (int i = 0; i < 2; i++) {
        state.ears[i].rush_target = RUSH_LOUDNESS * sqrtf(rush[i]);
        state.ears[i].trickle_target = LOUDNESS * sqrtf(trickle[i]);
    }
    const direction_t middle = { .distance = total > 0.0f ? distance / total : 0.0f, .front = 1.0f };
    state.cutoff = space_cutoff(&middle);
    state.speed_target = total > 0.0f ? speed / total : 0.0f;
}

void brook_update(const sound_frame_t* f) {
    if (!state.started || fabsf(f->time - state.last) >= INTERVAL) {
        look_around(f);
        state.last = f->time;
    }
    if (!state.started) {
        for (int i = 0; i < 2; i++) {
            state.ears[i].rush = state.ears[i].rush_target;
            state.ears[i].trickle = state.ears[i].trickle_target;
        }
        state.speed = state.speed_target;
        state.started = true;
    }
}

//=== bubbles ==================================================================
static const part_t* choose_part(void) {
    float r = rng_float(&state.rng) * state.energy;
    int i = 0;
    while (i < state.num_parts - 1 && r >= state.parts[i].energy) {
        r -= state.parts[i++].energy;
    }
    return &state.parts[i];
}

static void add_bubble(bool gluck) {
    for (int i = 0; i < MAX_BUBBLES; i++) {
        bubble_t* b = &state.bubbles[i];
        if (b->gain > SILENT) {
            continue;
        }
        rng_t* rng = &state.rng;
        const part_t* part = choose_part();
        // more water makes larger bubbles
        const float large = smooth(0.8f, 7.0f, part->width), r = rng_float(rng);
        const float pitch = gluck ? rng_range(rng, 330.0f, 560.0f) : mix(480.0f, 300.0f, large) * exp2f(3.2f * r);
        const float radius = 3.0f / pitch;
        const float decay = (gluck ? 0.6f : 1.3f) * (0.13f / radius + 0.0072f / (radius * sqrtf(radius)));
        const float cut = pitch / space_cutoff(&part->direction);
        // most are soft, and a few are loud
        const float u = rng_float(rng), loud = gluck ? rng_range(rng, 1.5f, 3.5f) : 0.3f + 1.9f * u * u * u;
        const float rise = gluck ? rng_range(rng, 0.5f, 1.0f) : rng_range(rng, -0.02f, 0.12f);
        *b = (bubble_t){
            .pitch = pitch / state.rate,
            .rise = pitch * decay * rise / (state.rate * state.rate),
            .gain = BUBBLE_LOUDNESS * sqrtf(state.energy) * loud * sqrtf(4.0f * decay / BUBBLES_PER_SECOND)
                / sqrtf(1.0f + cut * cut),
            .decay = expf(-decay / state.rate),
            .pan = part->direction.pan,
        };
        return;
    }
}

static void render_bubble(bubble_t* b, block_t* out) {
    for (int i = 0; i < BLOCK_SIZE; i++) {
        const float x = b->gain * fast_sin(b->phase);
        out->left[i] += x * b->pan.left;
        out->right[i] += x * b->pan.right;
        b->phase += b->pitch;
        b->phase -= floorf(b->phase);
        b->pitch += b->rise;
        b->gain *= b->decay;
    }
}

//=== noise ====================================================================
static const float murmur_pitches[NUM_MURMUR] = { 300.0f, 500.0f, 830.0f, 1400.0f, 2300.0f, 3900.0f, 7000.0f };

// Both ears hear the same brook, so they share the changes.
static void update_murmur(void) {
    static const float gains[NUM_MURMUR] = { 2.0f, 3.9f, 2.6f, 2.0f, 1.0f, 0.42f, 0.26f };
    for (int i = 0; i < NUM_MURMUR; i++) {
        // about 7 times a second in calm water, and 20 times where it falls
        const float a = (0.10f + 0.02f * (float)i) * mix(0.45f, 1.4f, state.speed);
        float* wave = &state.murmur_wave[i];
        *wave += a * (noise_next(&state.waves) - *wave);
        // the average deviation of 'even' is 1
        const float even = *wave * sqrtf(3.0f * (2.0f - a) / a);
        // fast water sounds brighter
        const float bright = exp2f((state.speed - 0.5f) * 0.35f * ((float)i - 2.0f));
        state.murmur[i] = gains[i] * bright * expf((0.42f + 0.05f * (float)i) * even - 0.2f);
    }
}

// 'before': the volumes of the murmur at the start of the block
static void render_noise(ear_t* ear, const float* before, float* out) {
    static const float pitches[NUM_BANDS] = { 330.0f, 1050.0f, 3000.0f }, gains[NUM_BANDS] = { 6.5f, 3.4f, 0.75f };
    filter_params_t params[NUM_BANDS];
    float loud[NUM_BANDS];
    for (int i = 0; i < NUM_BANDS; i++) {
        params[i] = filter_params(pitches[i], 0.5f, state.rate);
        ear->waves[i] += (0.004f + 0.006f * (float)i) * (noise_next(&state.waves) - ear->waves[i]);
        loud[i] = gains[i] * (1.0f + 5.0f * ear->waves[i]);
    }
    filter_params_t murmur[NUM_MURMUR];
    for (int i = 0; i < NUM_MURMUR; i++) {
        murmur[i] = filter_params(murmur_pitches[i], 1.6f, state.rate);
    }
    const filter_params_t air = filter_params(state.cutoff, 0.6f, state.rate);
    const float a = dampf(5.0f, (float)BLOCK_SIZE / state.rate) / (float)BLOCK_SIZE;
    const float rush_step = a * (ear->rush_target - ear->rush);
    const float trickle_step = a * (ear->trickle_target - ear->trickle);
    const bool has_rush = fmaxf(ear->rush, ear->rush_target) > SILENT;
    const bool has_trickle = fmaxf(ear->trickle, ear->trickle_target) > SILENT;
    for (int i = 0; i < BLOCK_SIZE; i++) {
        const float x = noise_next(&ear->noise);
        ear->rush += rush_step;
        ear->trickle += trickle_step;
        float y = 0.0f;
        for (int k = 0; k < NUM_BANDS && has_rush; k++) {
            y += ear->rush * loud[k] * filter_next(&ear->bands[k], &params[k], x).band;
        }
        for (int k = 0; k < NUM_MURMUR && has_trickle; k++) {
            const float gain = mix(before[k], state.murmur[k], (float)i / (float)BLOCK_SIZE);
            y += ear->trickle * gain * filter_next(&ear->murmur[k], &murmur[k], x).band;
        }
        out[i] += filter_next(&ear->air, &air, y).low;
    }
}

void brook_render(block_t* block) {
    const float dt = (float)BLOCK_SIZE / state.rate;
    state.speed += 2.0f * dt * (state.speed_target - state.speed);
    // far away from all streams, no bubble can be heard
    if (BUBBLE_LOUDNESS * sqrtf(state.energy) > 1e-5f) {
        if (rng_float(&state.rng) < BUBBLES_PER_SECOND * mix(0.35f, 1.65f, state.speed) * dt) {
            add_bubble(false);
        }
        if (rng_float(&state.rng) < GLUCKS_PER_SECOND * dt) {
            add_bubble(true);
        }
    }
    for (int i = 0; i < MAX_BUBBLES; i++) {
        if (state.bubbles[i].gain > SILENT) {
            render_bubble(&state.bubbles[i], block);
        }
    }
    float before[NUM_MURMUR];
    memcpy(before, state.murmur, sizeof(before));
    update_murmur();
    render_noise(&state.ears[0], before, block->left);
    render_noise(&state.ears[1], before, block->right);
}
