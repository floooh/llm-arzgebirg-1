// LLM maintained
#pragma once
// Where the sun, the moon and the stars are in the late summer of 1450, seen from Schwarzenberg.
#include "base/common.h"

// Directions in the world: x is east, y is up, z is south.
typedef struct {
    vec3_t sun;
    vec3_t moon;
    vec3_t moon_north;          // the upper side of its disc on a map of the moon
    float moon_lit;             // how much of the disc is lit, 0: new moon, 1: full moon
    // The equator of the sky: to right ascension 0 and 90 degrees, and to the celestial pole.
    vec3_t equator[3];
} ephemeris_t;

// 'day' 0 is 28 August 1450 in the Julian calendar, 5 days after full moon. 'hour' is the time of a sundial: the sun is
// in the south at 12.
ephemeris_t ephemeris_get(int day, float hour);
