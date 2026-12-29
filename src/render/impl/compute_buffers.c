// LLM maintained
#include <assert.h>
#include "render/impl/compute_buffers.h"
#include "render/impl/render_internal.h"

#define NUM_STAGING (16)                // enough for a normal frame
#define STAGING_SIZE (64 * 1024)

static struct {
    sg_buffer staging[NUM_STAGING];     // each one can be used once per frame
    int num;                            // used in this frame
    uint32_t frame;
} state;

void compute_upload(sg_buffer dst, size_t offset, const void* data, size_t size) {
    if (state.frame != render_frame_index()) {
        state.frame = render_frame_index();
        state.num = 0;
    }
    sg_buffer src;
    const bool is_small = size <= STAGING_SIZE && state.num < NUM_STAGING;
    if (is_small) {
        sg_buffer* staging = &state.staging[state.num++];
        if (staging->id == SG_INVALID_ID) {
            *staging = sg_make_buffer(&(sg_buffer_desc){
                .usage = { .staging_buffer = true, .write_transient = true, .copy_src = true },
                .size = STAGING_SIZE,
                .label = "staging",
            });
        }
        src = *staging;
        sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { data, size }, .dst.buffer = src });
    } else {
        // While loading, and after a jump to another place: the picture is faded out, and hundreds of things are
        // created in one frame.
        src = sg_make_buffer(&(sg_buffer_desc){
            .usage.copy_src = true,
            .data = { data, size },
            .label = "upload",
        });
    }
    sg_copy_buffer_to_buffer(&(sg_copy_buffer_to_buffer_desc){
        .src.buffer = src,
        .dst = { .buffer = dst, .offset = offset },
        .size = size,
    });
    if (!is_small) {
        sg_destroy_buffer(src);
    }
}

void compute_list_init(compute_list_t* list, size_t max_size, const char* label) {
    for (int i = 0; i < COMPUTE_MAX_LISTS; i++) {
        list->bufs[i] = sg_make_buffer(&(sg_buffer_desc){
            .usage = { .storage_buffer = true, .write_transient = true },
            .size = max_size,
            .label = label,
        });
        list->views[i] = sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = list->bufs[i], .label = label });
    }
}

sg_view compute_list_write(compute_list_t* list, const void* data, size_t size) {
    if (list->frame != render_frame_index()) {
        list->frame = render_frame_index();
        list->num = 0;
    }
    assert(list->num < COMPUTE_MAX_LISTS);
    const int index = list->num++;
    sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { data, size }, .dst.buffer = list->bufs[index] });
    return list->views[index];
}
