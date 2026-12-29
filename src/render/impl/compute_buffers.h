// LLM maintained
#pragma once
// Getting data into storage buffers, only for the files *_compute.c.
#include <stddef.h>
#include "sokol_gfx.h"

// Copies data into a buffer which was created with 'copy_dst'. Not inside of a pass.
void compute_upload(sg_buffer dst, size_t offset, const void* data, size_t size);

// Data which is only used by one draw call. A buffer can't be written again after a draw call in the same frame, so
// there are several.
#define COMPUTE_MAX_LISTS (6)
typedef struct {
    sg_buffer bufs[COMPUTE_MAX_LISTS];
    sg_view views[COMPUTE_MAX_LISTS];
    int num;                    // written in this frame
    uint32_t frame;
} compute_list_t;
void compute_list_init(compute_list_t* list, size_t max_size, const char* label);
// up to COMPUTE_MAX_LISTS times in a frame, returns the view for the shader
sg_view compute_list_write(compute_list_t* list, const void* data, size_t size);
