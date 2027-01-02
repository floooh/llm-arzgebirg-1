// LLM maintained
#pragma once
// Slow camera moves over the landscape while nobody plays. The player and the settings don't change.
#include "player/camera.h"

// Starts by itself after this time without input, not at all if the time is 0.
void attract_init(float delay);
// Starts with the next view. With `fade`, the picture of the player gets dark first.
void attract_begin(bool fade);
// Starts at once. The number of the view starts at 1, 3.5 is the middle of the third view.
void attract_start(float view);
// Must be called when there was input. Returns true if this has ended the camera moves.
bool attract_input(void);
// `missing` is the number of things which weren't created yet in the last frame. The picture stays black before the
// next view until `is_silent` is set, because the sound gets stuck while everything is created.
void attract_update(float dt, int missing, bool is_silent);
// true as soon as the picture starts to get dark
bool attract_active(void);
// 0: normal picture, 1: black
float attract_fade(void);
// returns false if the view of the player is still visible
bool attract_view(camera_t* view);
// The middle of the current camera move, for its description. Returns false while it isn't visible.
bool attract_middle(camera_t* view);
