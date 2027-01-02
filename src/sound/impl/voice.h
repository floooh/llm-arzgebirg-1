// LLM maintained
#pragma once
// Turns the syllables of a call into samples.
#include "sound/calls.h"
#include "sound/impl/dsp.h"

typedef struct {
    float phase;                // of a tone, 0 to 1
    filter_t noise[2];
} syllable_state_t;

typedef struct {
    call_t call;
    syllable_state_t states[CALL_MAX_SYLLABLES];
    int first;                  // all syllables before this one are finished
    float time;                 // in seconds since the start of the call
    noise_t noise;
    float rate;                 // samples per second
} voice_t;

// Set 'call' before. 'time' is larger than 0 if the call has already started.
void voice_start(voice_t* v, float time, uint32_t seed, float rate);
// Overwrites BLOCK_SIZE samples. Returns false when the call is over.
bool voice_render(voice_t* v, float* out);
