// LLM maintained
//
// A feedback delay network: four delay lines, and each one gets a mix of the ends of all four. Their lengths have no
// common divisor, so that the echoes don't come at the same time again and again.
//
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "sound/impl/echo.h"

#define NUM_LINES (4)
#define DECAY_TIME (1.1f)       // in seconds, until the echo has -60 dB
#define HIGH_CUT (3800.0f)      // leaves swallow high tones
#define WET (0.55f)

static const float lengths[NUM_LINES] = { 0.0531f, 0.0737f, 0.0893f, 0.1129f };

typedef struct {
    float* samples;
    int num, pos;
    float gain, low;
} line_t;

static struct {
    line_t lines[NUM_LINES];
    float factor;
} state;

void echo_init(float rate) {
    state.factor = lowpass_factor(HIGH_CUT, rate);
    for (int i = 0; i < NUM_LINES; i++) {
        line_t* line = &state.lines[i];
        free(line->samples);
        *line = (line_t){
            .num = (int)(lengths[i] * rate) | 1,
            .gain = powf(10.0f, -3.0f * lengths[i] / DECAY_TIME),
        };
        line->samples = calloc((size_t)line->num, sizeof(float));
        assert(line->samples);
    }
}

void echo_render(block_t* block) {
    for (int i = 0; i < BLOCK_SIZE; i++) {
        float out[NUM_LINES], sum = 0.0f;
        for (int k = 0; k < NUM_LINES; k++) {
            line_t* line = &state.lines[k];
            line->low += state.factor * (line->samples[line->pos] - line->low);
            out[k] = line->gain * line->low;
            sum += out[k];
        }
        for (int k = 0; k < NUM_LINES; k++) {
            line_t* line = &state.lines[k];
            // a Householder matrix, it keeps the energy
            line->samples[line->pos] = flush(block->echo[i] + out[k] - 0.5f * sum);
            line->pos = line->pos + 1 < line->num ? line->pos + 1 : 0;
        }
        block->left[i] += WET * (out[0] - out[2]);
        block->right[i] += WET * (out[1] - out[3]);
    }
}
