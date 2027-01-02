// LLM maintained
#include <string.h>
#include "sound/soundscape.h"
#include "sound/impl/animals.h"
#include "sound/impl/brook.h"
#include "sound/impl/echo.h"
#include "sound/impl/hum.h"
#include "sound/impl/wind.h"

#define LOUDNESS (1.8f)         // of everything, the loudest places should nearly reach the limit

static struct {
    sound_params_t params;
    block_t block;              // the last one, maybe only a part of it was needed
    int used;
} state = {
    .params = { .volume = 1.0f, .layers = { 1.0f, 1.0f, 1.0f, 1.0f }, .bird_calls = 1.35f },
};

sound_params_t* soundscape_params(void) {
    return &state.params;
}

void soundscape_init(int rate) {
    state.used = BLOCK_SIZE;
    wind_init((float)rate);
    brook_init((float)rate);
    animals_init((float)rate);
    hum_init((float)rate);
    echo_init((float)rate);
}

void soundscape_update(const sound_frame_t* frame) {
    wind_update(frame);
    brook_update(frame);
    animals_update(frame);
    hum_update(frame);
}

// Loud sounds are pressed together instead of cut off. Soft ones stay as they are.
static float limit(float x) {
    x = vm_clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

static void render_block(block_t* out) {
    block_t layers[SOUND_NUM_LAYERS];
    memset(layers, 0, sizeof(layers));
    memset(out, 0, sizeof(*out));
    wind_render(&layers[SOUND_WIND]);
    brook_render(&layers[SOUND_WATER]);
    animals_render(&layers[SOUND_INSECTS], &layers[SOUND_BIRDS]);
    hum_render(&layers[SOUND_INSECTS]);
    for (int k = 0; k < SOUND_NUM_LAYERS; k++) {
        const float gain = state.params.layers[k];
        for (int i = 0; i < BLOCK_SIZE; i++) {
            out->left[i] += gain * layers[k].left[i];
            out->right[i] += gain * layers[k].right[i];
            out->echo[i] += gain * layers[k].echo[i];
        }
    }
    echo_render(out);
    const float volume = LOUDNESS * state.params.volume;
    for (int i = 0; i < BLOCK_SIZE; i++) {
        out->left[i] = limit(volume * out->left[i]);
        out->right[i] = limit(volume * out->right[i]);
    }
}

void soundscape_render(float* samples, int num) {
    for (int i = 0; i < num; i++) {
        if (state.used == BLOCK_SIZE) {
            render_block(&state.block);
            state.used = 0;
        }
        samples[2 * i] = state.block.left[state.used];
        samples[2 * i + 1] = state.block.right[state.used++];
    }
}
