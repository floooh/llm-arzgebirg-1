// LLM maintained
#pragma once
// The pixels of a texture in memory, 4 bytes each (RGBA).
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int width, height;          // of the first mip level
    int num_layers, num_mips;
    // First all layers of the largest mip level, then of the next one. 0: not painted, or already freed
    uint8_t* data;
    size_t size;                // in bytes
} pixels_t;
