// LLM maintained
#pragma once
// Everything which can be changed while the program is running, and which isn't a part of a module.
#include "base/common.h"

typedef struct {
    float day;              // nights since the start, 28 August 1450
    float hour;             // time of day, 0 to 24
    float day_speed;        // hours for each minute of real time
    float weather;          // 0: clear sky, 1: heavy clouds
    float fog;              // 0: none, 0.5: the valleys are full of it, 1: everywhere
    float fov;              // vertical, in degrees
    bool text, stats;       // on the screen
    struct { bool terrain, buildings, water, shadows; } show;
} settings_t;
