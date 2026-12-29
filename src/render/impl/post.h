// LLM maintained
#pragma once
// Tone mapping and colors.
#include "render/render.h"

void post_init(void);
// 'scene' has this size, call this after the size has changed
void post_resize(int width, int height);
// inside of the display pass
void post_draw(sg_view scene, float fade);
