// LLM maintained
#pragma once
// What one hears at a place: wind, water, grasshoppers and birds. Everything is computed, there are no recordings. It
// knows nothing about sound devices, so that tools/sounddump.c can also use it.
#include "base/common.h"

typedef enum { SOUND_WIND, SOUND_WATER, SOUND_INSECTS, SOUND_BIRDS, SOUND_NUM_LAYERS } sound_layer_t;

// Who listens, and when.
typedef struct {
    vec3_t eye;
    float yaw;          // radians, 0 is north
    float hour;         // 0 to 24
    float weather;      // 0: clear sky, 1: heavy clouds
    float fog;          // 0 to 1
    float wind;         // factor for its strength
    float time;         // in seconds, the plants move with the same gusts
} sound_frame_t;

// Can be changed at any time.
typedef struct {
    float volume;
    float layers[SOUND_NUM_LAYERS];     // factors
    float bird_calls;                   // factor for how often birds sing, not for their number
} sound_params_t;

sound_params_t* soundscape_params(void);
// The world must be complete. 'rate': samples per second
void soundscape_init(int rate);
void soundscape_update(const sound_frame_t* frame);
// Adds nothing, overwrites 'num' pairs of samples: left, right.
void soundscape_render(float* samples, int num);
