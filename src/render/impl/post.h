// LLM maintained
#pragma once
// Tone mapping and colors.
#include "render/render.h"

void post_init(void);
// inside of the display pass
void post_draw(sg_view scene, float fade);
