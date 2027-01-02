// LLM maintained
//------------------------------------------------------------------------------
//  Development tool: writes what one hears at a place, or the calls of a single
//  animal, as a WAV file. Nothing is played. tools/spectrogram.py makes pictures
//  of the files.
//
//  sounddump file.wav [name=value ...]
//      x=, z=, yaw=    the listener, like in src/app/args.h
//      height=         of the ears above the ground (default: 1.7)
//      hour=, weather=, fog=
//      seconds=        (default: 20)
//      speed=          walks straight ahead, in meters per second
//      only=           wind, water, insects or birds
//      animal=         calls of this animal, see src/sound/impl/calls.c for the
//                      names. Without the world, and with a pause in between
//      seed=           other calls of the same animal
//------------------------------------------------------------------------------
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sound/calls.h"
#include "sound/soundscape.h"
#include "world/ground.h"
#include "world/worldgen.h"

#define RATE (48000)

static int num_args;
static char** args;

static const char* arg(const char* name) {
    const size_t len = strlen(name);
    for (int i = 2; i < num_args; i++) {
        if (0 == strncmp(args[i], name, len) && args[i][len] == '=') {
            return args[i] + len + 1;
        }
    }
    return 0;
}

static float number(const char* name, float default_value) {
    const char* text = arg(name);
    return text ? strtof(text, 0) : default_value;
}

static void write_u32(FILE* file, uint32_t x) {
    const uint8_t bytes[4] = { (uint8_t)x, (uint8_t)(x >> 8), (uint8_t)(x >> 16), (uint8_t)(x >> 24) };
    fwrite(bytes, 1, 4, file);
}

// 16 bit, stereo
static bool write_wav(const char* path, const float* samples, int num) {
    FILE* file = fopen(path, "wb");
    if (!file) {
        return false;
    }
    const uint32_t size = (uint32_t)num * 4;
    fwrite("RIFF", 1, 4, file);
    write_u32(file, 36 + size);
    fwrite("WAVEfmt ", 1, 8, file);
    write_u32(file, 16);
    write_u32(file, 1 | (2 << 16));
    write_u32(file, RATE);
    write_u32(file, RATE * 4);
    write_u32(file, 4 | (16 << 16));
    fwrite("data", 1, 4, file);
    write_u32(file, size);
    for (int i = 0; i < num; i++) {
        const int l = (int)lrintf(vm_clamp(samples[2 * i], -1.0f, 1.0f) * 32767.0f);
        const int r = (int)lrintf(vm_clamp(samples[2 * i + 1], -1.0f, 1.0f) * 32767.0f);
        write_u32(file, ((uint32_t)l & 0xFFFF) | ((uint32_t)r << 16));
    }
    return 0 == fclose(file);
}

static void render_animal(const char* name, float* samples, int num) {
    for (int animal = 0; animal < NUM_ANIMALS; animal++) {
        if (0 != strcmp(name, animal_name((animal_t)animal))) {
            continue;
        }
        float* mono = calloc((size_t)num, sizeof(float));
        rng_t rng = rng_init((uint32_t)number("seed", 1.0f) * 7919u);
        // with a pause after each call
        for (int pos = 0; mono && pos < num; pos += RATE / 2) {
            static call_t call;
            call_create(&call, (animal_t)animal, &rng);
            pos += call_render(&call, &mono[pos], num - pos, RATE);
        }
        for (int i = 0; i < num && mono; i++) {
            samples[2 * i] = samples[2 * i + 1] = 0.5f * mono[i];
        }
        free(mono);
        return;
    }
    printf("unknown animal: %s\n", name);
}

static void render_place(float* samples, int num) {
    while (worldgen_step()) { }
    static const char* layers[SOUND_NUM_LAYERS] = { "wind", "water", "insects", "birds" };
    const char* only = arg("only");
    for (int i = 0; i < SOUND_NUM_LAYERS && only; i++) {
        soundscape_params()->layers[i] = 0 == strcmp(only, layers[i]) ? 1.0f : 0.0f;
    }
    const float yaw = vm_radians(number("yaw", 0.0f)), speed = number("speed", 0.0f);
    sound_frame_t f = {
        .eye = { number("x", 0.0f), 0.0f, number("z", 0.0f) },
        .yaw = yaw,
        .hour = number("hour", 9.5f),
        .weather = number("weather", 0.5f),
        .fog = number("fog", 0.0f),
        .wind = 1.0f,
        .time = number("time", 0.0f),
    };
    soundscape_init(RATE);
    // the same steps as with 60 frames per second
    const int step = RATE / 60;
    const clock_t start = clock();
    for (int pos = 0; pos + step <= num; pos += step) {
        f.eye.y = ground_height(f.eye.x, f.eye.z) + number("height", 1.7f);
        soundscape_update(&f);
        soundscape_render(&samples[2 * pos], step);
        f.time += 1.0f / 60.0f;
        f.eye.x += speed * sinf(yaw) / 60.0f;
        f.eye.z -= speed * cosf(yaw) / 60.0f;
    }
    const double ms = 1000.0 * (double)(clock() - start) / CLOCKS_PER_SEC;
    printf("%.3f ms for each frame with 1/60 s\n", ms / ((double)num / step));
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printf("usage: sounddump file.wav [name=value ...], see tools/sounddump.c\n");
        return 1;
    }
    num_args = argc;
    args = argv;
    const int num = (int)(number("seconds", 20.0f) * RATE);
    float* samples = calloc((size_t)num, 2 * sizeof(float));
    if (!samples) {
        return 1;
    }
    if (arg("animal")) {
        render_animal(arg("animal"), samples, num);
    } else {
        render_place(samples, num);
    }
    float peak = 0.0f;
    double sum = 0.0;
    for (int i = 0; i < 2 * num; i++) {
        peak = fmaxf(peak, fabsf(samples[i]));
        sum += (double)samples[i] * (double)samples[i];
    }
    printf("%s: %.1f dB, peak %.2f\n", argv[1], 10.0 * log10(sum / (2.0 * num) + 1e-12), (double)peak);
    const bool ok = write_wav(argv[1], samples, num);
    free(samples);
    return ok ? 0 : 1;
}
