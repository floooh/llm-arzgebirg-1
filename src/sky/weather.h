// LLM maintained
#pragma once
// How the weather changes from hour to hour. No rendering.

typedef struct {
    float clouds;           // 0: clear sky, 1: heavy clouds
    float fog;              // 0: none, 0.5: the valleys are full of it, 1: everywhere
} weather_t;

// The same day and hour always have the same weather. 'day': nights since 28 August 1450, 'hour': 0 to 24
weather_t weather_get(float day, float hour);
