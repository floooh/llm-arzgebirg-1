// LLM maintained
//
// Each species has a function which writes a list of syllables. The pitches and times follow spectrograms of real
// recordings. tools/sounddump.c writes single calls to a file, to compare them.
//
#include <assert.h>
#include "sound/calls.h"

static const char* names[NUM_ANIMALS] = {
    [ANIMAL_BOW_WINGED] = "bow-winged", [ANIMAL_MEADOW_GRASSHOPPER] = "meadow-grasshopper",
    [ANIMAL_GREEN_GRASSHOPPER] = "green-grasshopper", [ANIMAL_BUSH_CRICKET] = "bush-cricket",
    [ANIMAL_ROBIN] = "robin", [ANIMAL_WREN] = "wren", [ANIMAL_CHIFFCHAFF] = "chiffchaff",
    [ANIMAL_COAL_TIT] = "coal-tit", [ANIMAL_GREAT_TIT] = "great-tit", [ANIMAL_NUTHATCH] = "nuthatch",
    [ANIMAL_CHAFFINCH] = "chaffinch", [ANIMAL_YELLOWHAMMER] = "yellowhammer", [ANIMAL_SKYLARK] = "skylark",
    [ANIMAL_BUZZARD] = "buzzard", [ANIMAL_RAVEN] = "raven", [ANIMAL_JAY] = "jay",
    [ANIMAL_BLACK_WOODPECKER] = "black-woodpecker", [ANIMAL_WOOD_PIGEON] = "wood-pigeon",
    [ANIMAL_GREY_WAGTAIL] = "grey-wagtail", [ANIMAL_SPARROW] = "sparrow", [ANIMAL_TAWNY_OWL] = "tawny-owl",
};

const char* animal_name(animal_t animal) {
    return names[animal];
}

//=== helpers ==================================================================
// Fills in what most syllables have in common. Ignores it when the call is full.
static void add(call_t* call, float start, syllable_t s) {
    if (call->num == CALL_MAX_SYLLABLES) {
        return;
    }
    s.start = start;
    s.gain = s.gain > 0.0f ? s.gain : 1.0f;
    s.attack = s.attack > 0.0f ? s.attack : 0.2f;
    s.release = s.release > 0.0f ? s.release : 0.35f;
    s.falloff = s.falloff > 0.0f ? s.falloff : 0.15f;
    call->syllables[call->num++] = s;
    call->length = fmaxf(call->length, start + s.length);
}

// A factor close to 1. 'amount' is in octaves.
static float vary(rng_t* rng, float amount) {
    return exp2f(rng_range(rng, -amount, amount));
}

// the same one again and again, returns the time after the last one
static float repeat(call_t* call, float t, int num, float period, syllable_t s, rng_t* rng) {
    for (int i = 0; i < num; i++) {
        add(call, t, s);
        t += period * vary(rng, 0.03f);
    }
    return t;
}

//=== insects ==================================================================
// Three verses, each one is shorter and the first one is the loudest. They get louder and sound like metal.
static void bow_winged(call_t* call, rng_t* rng) {
    float t = 0.0f, length = rng_range(rng, 2.0f, 2.8f);
    const float pitch = 8500.0f * vary(rng, 0.1f), pulse = rng_range(rng, 11.0f, 14.0f);
    const int num = 2 + rng_int(rng, 3);
    for (int i = 0; i < num; i++) {
        add(call, t, (syllable_t){
            .length = length, .pitch = { pitch, pitch, pitch * 1.05f }, .gain = i == 0 ? 1.0f : 0.8f,
            .attack = 0.75f, .release = 0.05f, .pulse = pulse, .pulse_depth = 0.75f, .buzz = 78.0f, .buzz_depth = 0.8f,
            .noise = 1.0f, .width = 1.1f,
        });
        t += length + rng_range(rng, 1.3f, 2.0f);
        length *= 0.78f;
    }
}

// "sräsräsräsräsrä", about 10 strokes in a bit more than a second
static void meadow_grasshopper(call_t* call, rng_t* rng) {
    const float pitch = 7600.0f * vary(rng, 0.1f), rate = rng_range(rng, 7.5f, 10.0f);
    const int num = 8 + rng_int(rng, 6);
    for (int i = 0; i < num; i++) {
        add(call, (float)i / rate, (syllable_t){
            .length = 0.78f / rate, .pitch = { pitch * 0.94f, pitch, pitch * 1.06f },
            .gain = 0.45f + 0.55f * smooth(0.0f, 4.0f, (float)i), .attack = 0.45f, .release = 0.2f,
            .buzz = 115.0f, .buzz_depth = 0.5f, .noise = 1.0f, .width = 1.2f,
        });
    }
}

// ticks like an alarm clock, slowly getting louder for 10 to 20 seconds
static void green_grasshopper(call_t* call, rng_t* rng) {
    const float pitch = 9000.0f * vary(rng, 0.1f);
    add(call, 0.0f, (syllable_t){
        .length = rng_range(rng, 10.0f, 18.0f), .pitch = { pitch, pitch, pitch }, .attack = 0.6f, .release = 0.03f,
        .pulse = rng_range(rng, 13.0f, 16.0f), .pulse_depth = 1.0f, .buzz = 64.0f, .buzz_depth = 0.6f,
        .noise = 1.0f, .width = 1.0f,
    });
}

// a loud buzz in the evening and at night, for many seconds without a pause
static void bush_cricket(call_t* call, rng_t* rng) {
    const float pitch = 8600.0f * vary(rng, 0.06f);
    add(call, 0.0f, (syllable_t){
        .length = rng_range(rng, 18.0f, 28.0f), .pitch = { pitch, pitch, pitch }, .attack = 0.06f, .release = 0.04f,
        .pulse = rng_range(rng, 30.0f, 36.0f), .pulse_depth = 0.85f, .noise = 1.0f, .width = 0.55f,
    });
}

// Silvery phrases of four to six motifs. High and thin ones alternate with lower and fuller ones.
static void robin(call_t* call, rng_t* rng) {
    float t = 0.0f;
    bool high = rng_float(rng) < 0.7f;
    for (int i = 0, num = 4 + rng_int(rng, 3); i < num; i++, high = !high) {
        const float base = high ? rng_range(rng, 5800.0f, 7900.0f) : rng_range(rng, 2500.0f, 4000.0f);
        if (rng_float(rng) < 0.25f) {
            // a fast trill, which falls or rises a bit
            const float length = rng_range(rng, 0.035f, 0.06f), bend = vary(rng, 0.35f), drift = vary(rng, 0.03f);
            float pitch = base;
            for (int k = 0, notes = 4 + rng_int(rng, 6); k < notes; k++) {
                add(call, t, (syllable_t){
                    .length = length, .pitch = { pitch * bend, pitch * vary(rng, 0.04f), pitch / bend },
                    .gain = (high ? 0.55f : 0.9f) * rng_range(rng, 0.7f, 1.0f),
                });
                pitch *= drift;
                t += length * 1.3f;
            }
            t += 0.03f;
        } else {
            // A cascade: each note is different, but starts close to the end of the last one.
            float pitch = base * vary(rng, 0.25f);
            for (int k = 0, notes = 3 + rng_int(rng, 5); k < notes; k++) {
                const float length = rng_range(rng, 0.04f, 0.13f);
                // back to the base, otherwise it would wander away
                const float end = mix(pitch, base, 0.5f) * vary(rng, 0.35f);
                add(call, t, (syllable_t){
                    .length = length, .pitch = { pitch, sqrtf(pitch * end) * vary(rng, 0.25f), end },
                    .gain = (high ? 0.6f : 1.0f) * rng_range(rng, 0.5f, 1.0f), .attack = 0.15f, .release = 0.2f,
                    .vibrato = 38.0f, .vibrato_depth = rng_float(rng) < 0.25f ? 0.05f : 0.0f,
                });
                // some notes hang together
                t += length * (rng_float(rng) < 0.5f ? 0.92f : 1.25f);
                pitch = end * vary(rng, 0.1f);
            }
            t += 0.03f;
        }
    }
}

// Very loud for such a small bird: five seconds of fast notes, with hard trills in between.
static void wren(call_t* call, rng_t* rng) {
    float t = 0.0f;
    for (int i = 0, num = 7 + rng_int(rng, 3); i < num; i++) {
        if (i % 3 == 2 || i == num - 1) {
            const float pitch = rng_range(rng, 4200.0f, 5800.0f), period = rng_range(rng, 0.07f, 0.10f);
            t = repeat(call, t, 7 + rng_int(rng, 5), period, (syllable_t){
                .length = period * 0.55f, .pitch = { pitch * 1.32f, pitch, pitch * 0.76f }, .attack = 0.12f,
            }, rng) + 0.03f;
        } else {
            // two or three different notes, once or several times
            syllable_t motif[3];
            const int notes = 2 + rng_int(rng, 2);
            for (int k = 0; k < notes; k++) {
                const float pitch = rng_range(rng, 3900.0f, 6900.0f), bend = vary(rng, 0.4f);
                motif[k] = (syllable_t){
                    .length = rng_range(rng, 0.05f, 0.12f),
                    .pitch = { pitch * bend, pitch * vary(rng, 0.2f), pitch / bend },
                    .gain = rng_range(rng, 0.6f, 1.0f),
                };
            }
            for (int k = 0, times = 1 + rng_int(rng, 3); k < times * notes; k++) {
                add(call, t, motif[k % notes]);
                t += motif[k % notes].length + 0.022f;
            }
        }
    }
}

// "zilp zalp zalp zilp": each note falls steeply, and then has a small hook at one of three pitches
static void chiffchaff(call_t* call, rng_t* rng) {
    float t = 0.0f;
    for (int i = 0, num = 8 + rng_int(rng, 10); i < num; i++) {
        static const float ends[3] = { 4700.0f, 4000.0f, 3500.0f };
        const int kind = rng_int(rng, 3);
        const float end = ends[kind] * vary(rng, 0.02f), hook = kind == 0 ? 0.88f : 1.20f;
        add(call, t, (syllable_t){
            .length = 0.055f, .pitch = { 8000.0f, end * 1.33f, end * 1.02f }, .attack = 0.1f, .release = 0.1f,
        });
        add(call, t + 0.050f, (syllable_t){
            .length = 0.075f, .pitch = { end * 1.02f, end, end * hook }, .gain = 0.9f, .attack = 0.08f, .release = 0.6f,
        });
        t += rng_range(rng, 0.29f, 0.36f);
    }
}

// "wize wize wize", thin and high: an arch, and a short low note
static void coal_tit(call_t* call, rng_t* rng) {
    const float pitch = 6700.0f * vary(rng, 0.14f), period = rng_range(rng, 0.26f, 0.36f);
    float t = 0.0f;
    for (int i = 0, num = 4 + rng_int(rng, 6); i < num; i++) {
        add(call, t, (syllable_t){
            .length = period * 0.28f, .pitch = { pitch * 0.90f, pitch * 0.92f, pitch * 0.94f }, .gain = 0.7f,
        });
        add(call, t + period * 0.34f, (syllable_t){
            .length = period * 0.5f, .pitch = { pitch * 0.84f, pitch * 1.10f, pitch * 1.05f },
        });
        t += period;
    }
}

// "zi-be zi-be zi-be", like a small saw
static void great_tit(call_t* call, rng_t* rng) {
    const float high = 5300.0f * vary(rng, 0.1f), low = 3900.0f * vary(rng, 0.08f);
    const float period = rng_range(rng, 0.36f, 0.46f);
    float t = 0.0f;
    for (int i = 0, num = 4 + rng_int(rng, 5); i < num; i++) {
        add(call, t, (syllable_t){
            .length = 0.10f, .pitch = { high * 1.07f, high, high * 0.98f }, .gain = 0.8f, .overtones = 1,
            .falloff = 0.06f,
        });
        add(call, t + 0.13f, (syllable_t){
            .length = period - 0.20f, .pitch = { low * 1.05f, low, low * 0.99f }, .overtones = 1, .falloff = 0.06f,
        });
        t += period;
    }
}

// loud whistles which a human could make
static void nuthatch(call_t* call, rng_t* rng) {
    const float pitch = 2450.0f * vary(rng, 0.08f);
    if (rng_float(rng) < 0.5f) {
        // "tuit tuit tuit"
        repeat(call, 0.0f, 4 + rng_int(rng, 5), rng_range(rng, 0.17f, 0.22f), (syllable_t){
            .length = 0.085f, .pitch = { pitch * 0.82f, pitch * 1.12f, pitch * 1.22f }, .overtones = 2,
            .falloff = 0.28f, .attack = 0.15f,
        }, rng);
    } else {
        // "wiiih wiiih wiiih"
        repeat(call, 0.0f, 4 + rng_int(rng, 4), rng_range(rng, 0.30f, 0.38f), (syllable_t){
            .length = 0.23f, .pitch = { pitch * 0.72f, pitch * 0.92f, pitch * 1.25f }, .overtones = 1,
            .falloff = 0.12f,
        }, rng);
    }
}

// "pink pink"
static void chaffinch(call_t* call, rng_t* rng) {
    const float pitch = 4300.0f * vary(rng, 0.06f);
    float t = 0.0f;
    for (int i = 0, num = 1 + rng_int(rng, 3); i < num; i++) {
        add(call, t, (syllable_t){
            .length = 0.034f, .pitch = { pitch * 0.70f, pitch * 1.12f, pitch * 0.88f }, .gain = 0.8f, .overtones = 1,
            .falloff = 0.25f,
        });
        add(call, t + 0.030f, (syllable_t){
            .length = 0.055f, .pitch = { pitch * 0.80f, pitch * 1.18f, pitch * 1.05f }, .overtones = 1,
            .falloff = 0.25f,
        });
        t += rng_range(rng, 0.28f, 0.42f);
    }
}

// "wie wie wie wie hab ich dich liiieb": the short hoarse notes get louder, the last two are long and thin
static void yellowhammer(call_t* call, rng_t* rng) {
    const float pitch = 4700.0f * vary(rng, 0.07f), period = rng_range(rng, 0.115f, 0.135f);
    const int num = 6 + rng_int(rng, 6);
    for (int i = 0; i < num; i++) {
        const float loud = 0.2f + 0.8f * step01(i, num), t = (float)i * period;
        add(call, t, (syllable_t){
            .length = period * 0.75f, .pitch = { pitch * 1.18f, pitch * 1.12f, pitch * 1.05f }, .gain = 0.7f * loud,
            .vibrato = 155.0f, .vibrato_depth = 0.16f,
        });
        add(call, t + 0.01f, (syllable_t){
            .length = period * 0.5f, .pitch = { pitch * 0.78f, pitch * 0.88f, pitch * 0.90f }, .gain = 0.6f * loud,
        });
    }
    // one of them is higher, in any order
    const float end = (float)num * period, high = 6250.0f * vary(rng, 0.05f), low = 4950.0f * vary(rng, 0.04f);
    const bool rising = rng_float(rng) < 0.6f;
    add(call, end, (syllable_t){
        .length = rising ? 0.5f : 0.3f, .pitch = { rising ? low : high, rising ? low : high, rising ? low : high },
        .gain = rising ? 0.8f : 0.45f, .attack = 0.1f, .vibrato = rising ? 145.0f : 0.0f, .vibrato_depth = 0.03f,
    });
    const float last = rising ? high : low;
    add(call, end + (rising ? 0.53f : 0.33f), (syllable_t){
        .length = rng_range(rng, 0.55f, 0.75f), .pitch = { last * 1.02f, last, last * 0.96f },
        .gain = rising ? 0.45f : 0.75f, .attack = 0.15f, .release = 0.5f, .vibrato = rising ? 0.0f : 145.0f,
        .vibrato_depth = 0.03f,
    });
}

// Sings for minutes without a pause: short motifs, each one two to five times. This is a part of it.
static void skylark(call_t* call, rng_t* rng) {
    float t = 0.0f;
    while (t < 11.0f && call->num < CALL_MAX_SYLLABLES - 24) {
        syllable_t motif[4];
        const int num = 1 + rng_int(rng, 4);
        for (int i = 0; i < num; i++) {
            const float pitch = rng_range(rng, 2500.0f, 5600.0f);
            motif[i] = (syllable_t){
                .length = rng_range(rng, 0.03f, 0.085f),
                .pitch = { pitch * vary(rng, 0.45f), pitch, pitch * vary(rng, 0.45f) },
                .gain = rng_range(rng, 0.45f, 1.0f), .overtones = 1, .falloff = 0.04f,
            };
            if (rng_float(rng) < 0.2f) {
                // a rolling tone
                motif[i].length = rng_range(rng, 0.12f, 0.22f);
                motif[i].vibrato = rng_range(rng, 35.0f, 60.0f);
                motif[i].vibrato_depth = rng_range(rng, 0.05f, 0.15f);
            }
        }
        for (int k = 0, times = 2 + rng_int(rng, 4); k < times; k++) {
            for (int i = 0; i < num; i++) {
                add(call, t, motif[i]);
                t += motif[i].length + 0.018f;
            }
        }
    }
}

// "hiääääh", like a cat. The first overtone is the loudest one.
static void buzzard(call_t* call, rng_t* rng) {
    const float pitch = 1350.0f * vary(rng, 0.1f);
    float t = 0.0f;
    for (int i = 0, num = 1 + rng_int(rng, 3); i < num; i++) {
        const float length = rng_range(rng, 0.6f, 0.95f);
        add(call, t, (syllable_t){
            .length = length * 0.16f, .pitch = { pitch * 0.72f, pitch * 1.06f, pitch * 1.18f }, .gain = 0.8f,
            .overtones = 5, .falloff = 0.75f, .formant = 2500.0f, .attack = 0.5f, .release = 0.1f, .noise = 0.06f,
            .width = 0.6f,
        });
        add(call, t + length * 0.145f, (syllable_t){
            .length = length * 0.855f, .pitch = { pitch * 1.18f, pitch * 1.0f, pitch * 0.74f },
            .overtones = 5, .falloff = 0.75f, .formant = 2500.0f, .attack = 0.03f, .release = 0.6f, .vibrato = 28.0f,
            .vibrato_depth = 0.012f, .noise = 0.10f, .width = 0.6f,
        });
        t += length + rng_range(rng, 1.5f, 3.0f);
    }
}

// "krok krok krok", deep and rough
static void raven(call_t* call, rng_t* rng) {
    const float pitch = 310.0f * vary(rng, 0.12f);
    repeat(call, 0.0f, 2 + rng_int(rng, 3), rng_range(rng, 0.42f, 0.55f), (syllable_t){
        .length = rng_range(rng, 0.20f, 0.28f), .pitch = { pitch * 0.9f, pitch * 1.08f, pitch * 0.92f },
        .overtones = 11, .falloff = 0.93f, .formant = 1150.0f, .attack = 0.15f, .pulse = 74.0f, .pulse_depth = 0.55f,
        .vibrato = 74.0f, .vibrato_depth = 0.06f, .noise = 0.18f, .width = 2.5f,
    }, rng);
}

// "rätsch", a hoarse scream
static void jay(call_t* call, rng_t* rng) {
    const float pitch = 1350.0f * vary(rng, 0.06f);
    repeat(call, 0.0f, 1 + rng_int(rng, 3), rng_range(rng, 0.5f, 0.8f), (syllable_t){
        .length = rng_range(rng, 0.24f, 0.36f), .pitch = { pitch * 1.1f, pitch, pitch * 0.9f }, .overtones = 6,
        .falloff = 0.9f, .formant = 2800.0f, .attack = 0.08f, .release = 0.25f, .vibrato = 155.0f,
        .vibrato_depth = 0.16f, .pulse = 155.0f, .pulse_depth = 0.4f, .noise = 0.6f, .width = 1.3f,
    }, rng);
}

// a long complaining "klieeeh", or "krrü krrü krrü" while it flies
static void black_woodpecker(call_t* call, rng_t* rng) {
    if (rng_float(rng) < 0.55f) {
        const float pitch = 1630.0f * vary(rng, 0.06f);
        add(call, 0.0f, (syllable_t){
            .length = 0.13f, .pitch = { pitch * 1.10f, pitch * 1.15f, pitch * 1.01f }, .overtones = 3,
            .falloff = 0.65f, .attack = 0.1f, .release = 0.15f,
        });
        add(call, 0.115f, (syllable_t){
            .length = rng_range(rng, 0.65f, 0.95f), .pitch = { pitch * 1.01f, pitch, pitch * 0.96f }, .gain = 0.8f,
            .overtones = 3, .falloff = 0.5f, .attack = 0.03f, .release = 0.35f,
        });
    } else {
        const float pitch = 1700.0f * vary(rng, 0.05f);
        repeat(call, 0.0f, 6 + rng_int(rng, 5), 0.24f, (syllable_t){
            .length = 0.17f, .pitch = { pitch * 0.95f, pitch * 1.06f, pitch * 0.98f }, .overtones = 3,
            .falloff = 0.3f, .pulse = 33.0f, .pulse_depth = 0.75f, .vibrato = 33.0f, .vibrato_depth = 0.10f,
        }, rng);
    }
}

// "gru-GRUUH-gru, gru-gru", three or four times
static void wood_pigeon(call_t* call, rng_t* rng) {
    static const struct { float start, length, pitch, gain; } notes[5] = {
        { 0.00f, 0.24f, 0.96f, 0.6f }, { 0.34f, 0.62f, 1.06f, 1.0f }, { 1.06f, 0.48f, 0.98f, 0.8f },
        { 1.76f, 0.26f, 1.00f, 0.7f }, { 2.10f, 0.42f, 0.97f, 0.7f },
    };
    const float pitch = 465.0f * vary(rng, 0.05f);
    const int num = 1 + rng_int(rng, 2);
    for (int i = 0; i < num * COUNTOF(notes) + 1; i++) {
        const int k = i % COUNTOF(notes);
        const float p = pitch * notes[k].pitch;
        // it ends with the first note
        add(call, 2.75f * (float)(i / COUNTOF(notes)) + notes[k].start, (syllable_t){
            .length = notes[k].length, .pitch = { p * 0.95f, p * 1.02f, p * 0.95f }, .gain = notes[k].gain,
            .overtones = 2, .falloff = 0.10f, .attack = 0.3f, .release = 0.4f, .noise = 0.10f, .width = 0.25f,
            .pulse = 26.0f, .pulse_depth = 0.25f,
        });
    }
}

// "ziss-zitt", sharp enough for the noise of the water
static void grey_wagtail(call_t* call, rng_t* rng) {
    const float pitch = 6900.0f * vary(rng, 0.06f);
    float t = 0.0f;
    for (int i = 0, num = 1 + rng_int(rng, 2); i < num; i++) {
        add(call, t, (syllable_t){
            .length = rng_range(rng, 0.07f, 0.10f), .pitch = { pitch, pitch * 0.91f, pitch * 0.52f }, .attack = 0.10f,
            .overtones = 1, .falloff = 0.12f,
        });
        t += rng_range(rng, 0.16f, 0.21f);
    }
}

// "tschilp", and not very regular
static void sparrow(call_t* call, rng_t* rng) {
    float t = 0.0f;
    for (int i = 0, num = 2 + rng_int(rng, 6); i < num; i++) {
        const float pitch = 3500.0f * vary(rng, 0.14f), bend = vary(rng, 0.2f);
        add(call, t, (syllable_t){
            .length = rng_range(rng, 0.09f, 0.15f), .pitch = { pitch * 0.80f, pitch * 1.25f * bend, pitch * 0.74f },
            .gain = rng_range(rng, 0.6f, 1.0f), .overtones = 2, .falloff = 0.35f, .vibrato = 110.0f,
            .vibrato_depth = 0.07f, .noise = 0.05f, .width = 0.5f,
        });
        t += rng_range(rng, 0.25f, 0.75f);
    }
}

// The male: "huuh", a pause, and then a long trembling "hu-hu-huuuuh". The female answers with "ku-witt".
static void tawny_owl(call_t* call, rng_t* rng) {
    if (rng_float(rng) < 0.25f) {
        const float pitch = 1150.0f * vary(rng, 0.08f);
        add(call, 0.0f, (syllable_t){
            .length = 0.10f, .pitch = { pitch, pitch * 1.1f, pitch }, .gain = 0.6f, .overtones = 3, .falloff = 0.4f,
        });
        add(call, 0.14f, (syllable_t){
            .length = 0.24f, .pitch = { pitch * 0.95f, pitch * 1.45f, pitch * 1.75f }, .overtones = 3,
            .falloff = 0.4f, .noise = 0.06f, .width = 0.4f,
        });
        return;
    }
    const float pitch = 800.0f * vary(rng, 0.06f);
    add(call, 0.0f, (syllable_t){
        .length = 0.85f, .pitch = { pitch * 0.96f, pitch * 1.06f, pitch * 0.88f }, .overtones = 2, .falloff = 0.07f,
        .attack = 0.25f, .release = 0.4f,
    });
    float t = rng_range(rng, 2.6f, 3.6f);
    add(call, t, (syllable_t){
        .length = 0.11f, .pitch = { pitch * 0.9f, pitch * 0.95f, pitch * 0.9f }, .gain = 0.4f, .overtones = 1,
        .falloff = 0.07f,
    });
    t += 0.65f;
    add(call, t, (syllable_t){
        .length = 0.75f, .pitch = { pitch * 0.90f, pitch * 0.93f, pitch * 0.98f }, .gain = 0.7f, .overtones = 2,
        .falloff = 0.07f, .pulse = 13.0f, .pulse_depth = 0.85f, .attack = 0.2f, .release = 0.05f,
    });
    add(call, t + 0.74f, (syllable_t){
        .length = 0.95f, .pitch = { pitch * 1.0f, pitch * 1.05f, pitch * 0.86f }, .overtones = 2, .falloff = 0.07f,
        .attack = 0.08f, .release = 0.5f,
    });
}

//=== all ======================================================================
void call_create(call_t* call, animal_t animal, rng_t* rng) {
    static void (*const functions[NUM_ANIMALS])(call_t*, rng_t*) = {
        [ANIMAL_BOW_WINGED] = bow_winged, [ANIMAL_MEADOW_GRASSHOPPER] = meadow_grasshopper,
        [ANIMAL_GREEN_GRASSHOPPER] = green_grasshopper, [ANIMAL_BUSH_CRICKET] = bush_cricket,
        [ANIMAL_ROBIN] = robin, [ANIMAL_WREN] = wren, [ANIMAL_CHIFFCHAFF] = chiffchaff,
        [ANIMAL_COAL_TIT] = coal_tit, [ANIMAL_GREAT_TIT] = great_tit, [ANIMAL_NUTHATCH] = nuthatch,
        [ANIMAL_CHAFFINCH] = chaffinch, [ANIMAL_YELLOWHAMMER] = yellowhammer, [ANIMAL_SKYLARK] = skylark,
        [ANIMAL_BUZZARD] = buzzard, [ANIMAL_RAVEN] = raven, [ANIMAL_JAY] = jay,
        [ANIMAL_BLACK_WOODPECKER] = black_woodpecker, [ANIMAL_WOOD_PIGEON] = wood_pigeon,
        [ANIMAL_GREY_WAGTAIL] = grey_wagtail, [ANIMAL_SPARROW] = sparrow, [ANIMAL_TAWNY_OWL] = tawny_owl,
    };
    assert(functions[animal]);
    call->num = 0;
    call->length = 0.0f;
    functions[animal](call, rng);
}
