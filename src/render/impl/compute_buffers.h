// LLM maintained
#pragma once
// Getting data into storage buffers, only for the files *_compute.c.
#include <stddef.h>
#include "sokol_gfx.h"

// Copies data into a buffer which was created with 'copy_dst'. Not inside of a pass.
void compute_upload(sg_buffer dst, size_t offset, const void* data, size_t size);

// Data which is only used by one draw call. A buffer can't be written again after a draw call in the same frame, so
// there are several. They are created, and get larger, when it's necessary. Only the label must be set at the start.
// Buildings need the most: the simple and the detailed meshes in three shadow maps and in the scene.
#define COMPUTE_MAX_LISTS (8)
typedef struct {
    const char* label;
    sg_buffer bufs[COMPUTE_MAX_LISTS];
    sg_view views[COMPUTE_MAX_LISTS];
    size_t sizes[COMPUTE_MAX_LISTS];
    int num;                    // written in this frame
    uint32_t frame;
} compute_list_t;
// up to COMPUTE_MAX_LISTS times in a frame, returns the view for the shader
sg_view compute_list_write(compute_list_t* list, const void* data, size_t size);

// A storage buffer for pieces of data with different sizes, which come and go. It gets larger when it's full.
typedef struct { int first, num; } compute_gap_t;
typedef struct {
    const char* label;
    int stride;                 // bytes of an item, everything else is in items
    sg_buffer buf;
    sg_view view;
    int size;
    compute_gap_t* gaps;        // not used, sorted
    int num_gaps, cap_gaps;
} compute_pool_t;
void compute_pool_init(compute_pool_t* pool, int stride, const char* label);
// returns the first item. Not inside of a pass
int compute_pool_add(compute_pool_t* pool, const void* data, int num);
void compute_pool_remove(compute_pool_t* pool, int first, int num);
