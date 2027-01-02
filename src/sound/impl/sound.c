// LLM maintained
//
// The samples are computed in the main loop and not in a thread, because the web version has none. There are always
// enough of them for a quarter of a second, so a slow frame can't be heard.
//
#include <string.h>
#include "sokol_audio.h"
#include "sokol_log.h"
#include "sound/sound.h"

#define PACKET_SIZE (128)
#define NUM_PACKETS (96)
#define QUEUE_SIZE (PACKET_SIZE * NUM_PACKETS)
#define FADE_TIME (0.2f)        // in seconds

static struct {
    float volume;
    int num_silent;             // so many of the last samples in the queue are silent, not more than necessary
} state;

void sound_init(void) {
    saudio_setup(&(saudio_desc){
        .sample_rate = 48000,
        .num_channels = 2,
        .packet_frames = PACKET_SIZE,
        .num_packets = NUM_PACKETS,
        .logger.func = slog_func,
    });
    if (saudio_isvalid()) {
        // this can be another rate than the one from above
        soundscape_init(saudio_sample_rate());
    }
}

// the queue, and the buffers of the device
static int samples_ahead(void) {
    return QUEUE_SIZE + 2 * saudio_buffer_frames();
}

void sound_update(const sound_frame_t* frame, float volume) {
    if (!saudio_isvalid()) {
        return;
    }
    static float samples[2 * QUEUE_SIZE];
    int num = saudio_expect();
    num = num < QUEUE_SIZE ? num : QUEUE_SIZE;
    if (volume == 0.0f && state.volume == 0.0f) {
        if (num > 0) {
            memset(samples, 0, sizeof(samples));
            saudio_push(samples, num);
            state.num_silent = clampi(state.num_silent + num, 0, samples_ahead());
        }
        return;
    }
    state.num_silent = 0;
    soundscape_update(frame);
    soundscape_render(samples, num);
    const float step = 1.0f / (FADE_TIME * (float)saudio_sample_rate());
    const bool mono = saudio_channels() == 1;
    for (int i = 0; i < num; i++) {
        state.volume += vm_clamp(volume - state.volume, -step, step);
        const float left = state.volume * samples[2 * i], right = state.volume * samples[2 * i + 1];
        if (mono) {
            samples[i] = 0.5f * (left + right);
        } else {
            samples[2 * i] = left;
            samples[2 * i + 1] = right;
        }
    }
    if (num > 0) {
        saudio_push(samples, num);
    }
}

bool sound_is_silent(void) {
    return !saudio_isvalid() || saudio_suspended() || state.num_silent >= samples_ahead();
}

bool sound_is_waiting(void) {
    return saudio_isvalid() && saudio_suspended();
}

void sound_shutdown(void) {
    // also without sound_init()
    if (saudio_isvalid()) {
        saudio_shutdown();
    }
}
