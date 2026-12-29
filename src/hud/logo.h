// LLM maintained
#pragma once
// The sokol logo in the lower left corner. The web version has a link at the same place, see web/shell.html

void logo_init(void);
// in the display pass, this changes the viewport
void logo_draw(int framebuffer_height, float scale);
