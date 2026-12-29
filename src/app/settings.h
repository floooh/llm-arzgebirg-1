// LLM maintained
#pragma once
// Everything which can be changed while the program is running, and which isn't a part of a module.
#include "base/common.h"

typedef struct {
    float day;              // nights since the start, see render/impl/ephemeris.h
    float hour;             // time of day, 0 to 24
    float day_speed;        // hours for each minute of real time
    float weather;          // 0: clear sky, 1: heavy clouds
    float fov;              // vertical, in degrees
    bool text, stats;       // on the screen
    struct { bool terrain, buildings, water, shadows; } show;
} settings_t;
