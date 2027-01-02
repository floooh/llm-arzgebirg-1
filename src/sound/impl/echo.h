// LLM maintained
#pragma once
// Trunks and slopes reflect sounds many times. Without it, a bird sounds like it sits in a room without walls.
#include "sound/impl/dsp.h"

void echo_init(float rate);
// Takes block_t.echo, and adds the result to both sides.
void echo_render(block_t* block);
