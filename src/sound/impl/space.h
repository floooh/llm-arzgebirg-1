// LLM maintained
#pragma once
// Where a sound comes from, and how the way through the air changes it.
#include "sound/impl/dsp.h"

// Both ears together always have the same power. A sound from behind is a bit duller, see space_cutoff().
typedef struct {
    stereo_t pan;
    float front;            // 1: in front of the listener, -1: behind
    float distance;
} direction_t;

direction_t space_direction(vec3_t eye, float yaw, vec3_t pos);
// Air and leaves swallow high tones. Returns the frequency for a lowpass.
float space_cutoff(const direction_t* d);
