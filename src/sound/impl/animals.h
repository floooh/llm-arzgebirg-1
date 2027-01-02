// LLM maintained
#pragma once
// Which animals live where, and when they sing.
#include "sound/soundscape.h"
#include "sound/impl/dsp.h"

void animals_init(float rate);
void animals_update(const sound_frame_t* frame);
// adds the samples to the blocks
void animals_render(block_t* insects, block_t* birds);
