// LLM maintained
//
// The samples are computed in the main loop and not in a thread, because the web version has none. There are always
// enough of them for a quarter of a second, so a slow frame can't be heard.
//
#include "sokol_audio.h"
#include "sokol_log.h"
#include "sound/sound.h"

#define PACKET_SIZE (128)
#define NUM_PACKETS (96)
#define FADE_TIME (0.3f)        // in seconds

static struct {
    float volume;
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

void sound_update(const sound_frame_t* frame, float volume) {
    if (!saudio_isvalid()) {
        return;
    }
    if (volume == 0.0f && state.volume == 0.0f) {
        // the device plays silence when it gets nothing
        return;
    }
    static float samples[2 * PACKET_SIZE * NUM_PACKETS];
    soundscape_update(frame);
    int num = saudio_expect();
    num = num < PACKET_SIZE * NUM_PACKETS ? num : PACKET_SIZE * NUM_PACKETS;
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

bool sound_is_waiting(void) {
    return saudio_isvalid() && saudio_suspended();
}

void sound_shutdown(void) {
    // also without sound_init()
    if (saudio_isvalid()) {
        saudio_shutdown();
    }
}
