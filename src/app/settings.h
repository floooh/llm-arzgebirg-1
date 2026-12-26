// LLM maintained
#pragma once
// Everything which can be changed while the program is running, and which isn't a part of a module.
#include "base/common.h"

#if defined(__EMSCRIPTEN__)
#define IS_WEB (true)
#else
#define IS_WEB (false)
#endif
// size of the fullscreen button in the upper right corner of the web page, with its margin, see web/shell.html
#define WEB_BUTTON_SIZE (IS_WEB ? 50.0f : 0.0f)

typedef struct {
    float hour;             // time of day, 0 to 24
    float day_speed;        // hours for each minute of real time
    float weather;          // 0: clear sky, 1: heavy clouds
    float fov;              // vertical, in degrees
    bool help, stats;       // text on the screen
    struct { bool terrain, buildings, water, shadows; } show;
} settings_t;
