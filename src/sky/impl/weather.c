// LLM maintained
#include "sky/weather.h"
#include "base/noise.h"

#define MONTH (30 * 24)     // hours, then it starts again

// a smooth line through random numbers from 0 to 1, with a distance of 'period' hours
static float random_line(float hours, int period, int seed) {
    const float t = hours / (float)period;
    const int i = (int)floorf(t), n = MONTH / period;
    return mix(hash_float(hash2(i % n, seed)), hash_float(hash2((i + 1) % n, seed)), smooth(0.0f, 1.0f, t - (float)i));
}

// Fog comes in the evening, is dense at the end of the night, and disappears when the sun is higher.
static float night_fog(float hour) {
    if (hour > 12.0f) {
        return 0.5f * smooth(19.0f, 23.5f, hour);
    }
    return mix(0.5f, 1.0f, smooth(0.0f, 5.0f, hour)) * smooth(10.5f, 7.0f, hour);
}

// The seeds are chosen for the first day: a few clouds in the morning, and fog on the next morning.
weather_t weather_get(float day, float hour) {
    const float hours = floorf(day) * 24.0f + hour;
    const float line = 0.65f * random_line(hours, 6, 25) + 0.35f * random_line(hours, 2, 62);
    const float clouds = 0.05f + 0.85f * smooth(0.15f, 0.85f, line);
    // some nights have none, and it doesn't change in the middle of a night
    const int night = (int)floorf((hours + 12.0f) / 24.0f) % 30;
    const float strength = smooth(0.25f, 0.75f, hash_float(hash2(night, 111)));
    // clouds which are so low that they touch the hills
    const float low = 0.45f * smooth(0.72f, 0.88f, clouds);
    return (weather_t){ .clouds = clouds, .fog = fmaxf(0.62f * strength * night_fog(hour), low) };
}
