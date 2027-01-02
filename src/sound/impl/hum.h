// LLM maintained
#pragma once
// Bumblebees and flies which pass by.
#include "sound/soundscape.h"
#include "sound/impl/dsp.h"

void hum_init(float rate);
void hum_update(const sound_frame_t* frame);
void hum_render(block_t* block);
