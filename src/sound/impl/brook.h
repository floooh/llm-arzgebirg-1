// LLM maintained
#pragma once
// Streams and rivers: small ones gurgle, large ones roar.
#include "sound/soundscape.h"
#include "sound/impl/dsp.h"

void brook_init(float rate);
void brook_update(const sound_frame_t* frame);
void brook_render(block_t* block);
