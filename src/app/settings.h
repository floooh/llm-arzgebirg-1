// LLM maintained
#pragma once
// Everything which can be changed while the program is running, and which isn't a part of a module.
#include "base/common.h"

typedef struct {
    float day;              // nights since the start, 28 August 1450
    float hour;             // time of day, 0 to 24
    float day_length;       // minutes of real time for a day with its night, 0: the time stands still
    float weather;          // 0: clear sky, 1: heavy clouds
    float fog;              // 0: none, 0.5: the valleys are full of it, 1: everywhere
    float weather_change;   // factor for the speed, 0: clouds and fog stay as they are
    float fov;              // vertical, in degrees
    bool text, stats;       // on the screen
    bool sound;             // the volume is in soundscape_params()
    struct { bool terrain, buildings, water, shadows; } show;
} settings_t;
