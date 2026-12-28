// LLM maintained
#pragma once
// Slow camera moves over the landscape while nobody plays. The player and the settings don't change.
#include "base/common.h"

typedef struct {
    vec3_t eye;
    float yaw, pitch;       // radians
    float day, hour, weather;   // the views are always on the first day
    const char* name;       // of a landmark (UTF-8) in the current language, or 0
} attract_view_t;

// Starts by itself after this time without input, not at all if the time is 0.
void attract_init(float delay);
// Starts with the next view. With `fade`, the picture of the player gets dark first.
void attract_begin(bool fade);
// Starts at once. The number of the view starts at 1, 3.5 is the middle of the third view.
void attract_start(float view);
// Must be called when there was input. Returns true if this has ended the camera moves.
bool attract_input(void);
// `missing` is the number of things which weren't created yet in the last frame
void attract_update(float dt, int missing);
// true as soon as the picture starts to get dark
bool attract_active(void);
// 0: normal picture, 1: black
float attract_fade(void);
// returns false if the view of the player is still visible
bool attract_view(attract_view_t* view);
// The middle of the current camera move, for its description. Returns false while it isn't visible.
bool attract_middle(attract_view_t* view);
