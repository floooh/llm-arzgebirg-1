// LLM maintained
#pragma once
// The culling window of the debug UI: how much is drawn and how much is left out, and a view from above with the
// quadtree of the terrain. Everything is from the last frame.
#include <stdbool.h>

// returns false if nothing of the window is visible, then it doesn't need the data of the next frame
bool ui_culling_window(bool* open);
