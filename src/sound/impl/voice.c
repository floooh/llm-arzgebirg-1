// LLM maintained
#include <string.h>
#include <assert.h>
#include "sound/impl/voice.h"

#define STEP (16)               // pitch and volume change in a straight line between these samples
#define MAX_TONES (12)

// what a syllable sounds like at one moment
typedef struct {
    float pitch, gain;
    float tones[MAX_TONES];
} moment_t;

void voice_start(voice_t* v, float time, uint32_t seed, float rate) {
    memset(v->states, 0, sizeof(v->states));
    v->first = 0;
    v->time = time;
    v->noise.state = seed;
    v->rate = rate;
}

static float pulse(float rate, float depth, float t) {
    return rate > 0.0f ? 1.0f - depth * (0.5f + 0.5f * fast_sin(rate * t + 0.25f)) : 1.0f;
}

static moment_t moment(const syllable_t* s, float t, float rate) {
    moment_t m = { .pitch = s->pitch[0] };
    const float u = t / s->length;
    if (u <= 0.0f || u >= 1.0f) {
        return m;
    }
    // a parabola through the three pitches, in octaves
    const float a = log2f(s->pitch[0]), b = log2f(s->pitch[1]), c = log2f(s->pitch[2]);
    const float curve = a + u * (-3.0f * a + 4.0f * b - c) + u * u * 2.0f * (a - 2.0f * b + c);
    m.pitch = exp2f(curve + s->vibrato_depth * fast_sin(s->vibrato * t));
    m.gain = s->gain * smooth(0.0f, s->attack, u) * smooth(1.0f, 1.0f - s->release, u)
        * pulse(s->pulse, s->pulse_depth, t) * pulse(s->buzz, s->buzz_depth, t);
    float sum = 0.0f, loud = 1.0f;
    for (int i = 0; i <= s->overtones; i++) {
        const float pitch = m.pitch * (float)(i + 1);
        float tone = pitch < 0.45f * rate ? loud : 0.0f;
        if (s->formant > 0.0f) {
            const float octaves = log2f(pitch / s->formant) / 0.55f;
            tone /= 1.0f + octaves * octaves;
        }
        m.tones[i] = tone;
        sum += tone * tone;
        loud *= s->falloff;
    }
    const float scale = (1.0f - s->noise) / sqrtf(fmaxf(sum, 1e-6f));
    for (int i = 0; i <= s->overtones; i++) {
        m.tones[i] *= scale;
    }
    return m;
}

// 't' is the time of the first sample in the syllable, it can be negative
static void render_syllable(voice_t* v, const syllable_t* s, syllable_state_t* st, float t, float* out) {
    assert(s->overtones < MAX_TONES);
    const float dt = 1.0f / v->rate;
    moment_t a = moment(s, t, v->rate);
    for (int start = 0; start < BLOCK_SIZE; start += STEP) {
        const moment_t b = moment(s, t + (float)(start + STEP) * dt, v->rate);
        if (a.gain > 0.0f || b.gain > 0.0f) {
            // the frequencies of the noise are between center / edge and center * edge
            const float edge = exp2f(0.5f * s->width), q = 1.0f / (edge - 1.0f / edge);
            const float center = s->formant > 0.0f ? s->formant : b.pitch;
            const filter_params_t filter = filter_params(center, q, v->rate);
            // the narrower it is, the more the filter takes away
            const float loud = s->noise * 1.15f / sqrtf(fminf(2.0f * center / (q * v->rate), 1.0f));
            for (int i = 0; i < STEP; i++) {
                const float u = (float)i / (float)STEP;
                float x = 0.0f;
                if (s->noise < 1.0f) {
                    for (int k = 0; k <= s->overtones; k++) {
                        x += mix(a.tones[k], b.tones[k], u) * fast_sin(st->phase * (float)(k + 1));
                    }
                    st->phase += mix(a.pitch, b.pitch, u) * dt;
                    st->phase -= floorf(st->phase);
                }
                if (s->noise > 0.0f) {
                    const float once = filter_next(&st->noise[0], &filter, noise_next(&v->noise)).band;
                    x += loud * filter_next(&st->noise[1], &filter, once).band;
                }
                out[start + i] += mix(a.gain, b.gain, u) * x;
            }
        }
        a = b;
    }
}

bool voice_render(voice_t* v, float* out) {
    memset(out, 0, BLOCK_SIZE * sizeof(float));
    const float end = v->time + (float)BLOCK_SIZE / v->rate;
    const call_t* call = &v->call;
    for (int i = v->first; i < call->num && call->syllables[i].start < end; i++) {
        const syllable_t* s = &call->syllables[i];
        if (s->start + s->length > v->time) {
            render_syllable(v, s, &v->states[i], v->time - s->start, out);
        } else if (i == v->first) {
            v->first++;
        }
    }
    v->time = end;
    return end < call->length;
}

int call_render(const call_t* call, float* samples, int num, int rate) {
    static voice_t voice;
    voice.call = *call;
    voice_start(&voice, 0.0f, 1, (float)rate);
    int pos = 0;
    for (bool more = true; more && pos + BLOCK_SIZE <= num; pos += BLOCK_SIZE) {
        float block[BLOCK_SIZE];
        more = voice_render(&voice, block);
        for (int i = 0; i < BLOCK_SIZE; i++) {
            samples[pos + i] += block[i];
        }
    }
    return pos;
}
