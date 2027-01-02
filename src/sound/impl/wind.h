// LLM maintained
#pragma once
// Wind in the trees, in the grass and around the ears.
#include "sound/soundscape.h"
#include "sound/impl/dsp.h"

void wind_init(float rate);
void wind_update(const sound_frame_t* frame);
void wind_render(block_t* block);
