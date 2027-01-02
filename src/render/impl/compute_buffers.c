// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "render/impl/compute_buffers.h"
#include "render/impl/render_internal.h"

#define NUM_STAGING (32)                // enough for a normal frame
#define STAGING_SIZE (64 * 1024)

static struct {
    sg_buffer staging[NUM_STAGING];     // each one can be used once per frame
    int num;                            // used in this frame
    uint32_t frame;
} state;

static void copy(sg_buffer src, sg_buffer dst, size_t offset, size_t size) {
    sg_copy_buffer_to_buffer(&(sg_copy_buffer_to_buffer_desc){
        .src.buffer = src,
        .dst = { .buffer = dst, .offset = offset },
        .size = size,
    });
}

static sg_buffer next_staging(void) {
    sg_buffer* staging = &state.staging[state.num++];
    if (staging->id == SG_INVALID_ID) {
        *staging = sg_make_buffer(&(sg_buffer_desc){
            .usage = { .staging_buffer = true, .write_transient = true, .copy_src = true },
            .size = STAGING_SIZE,
            .label = "staging",
        });
    }
    return *staging;
}

// All staging buffers can be used again in a new frame. Must be called before 'num' is used or changed.
static void check_frame(void) {
    if (state.frame != render_frame_index()) {
        state.frame = render_frame_index();
        state.num = 0;
    }
}

void compute_upload(sg_buffer dst, size_t offset, const void* data, size_t size) {
    check_frame();
    const uint8_t* src = data;
    while (size > 0 && state.num < NUM_STAGING) {
        const size_t part = size < STAGING_SIZE ? size : STAGING_SIZE;
        const sg_buffer staging = next_staging();
        sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { src, part }, .dst.buffer = staging });
        copy(staging, dst, offset, part);
        src += part;
        offset += part;
        size -= part;
    }
    if (size > 0) {
        // While loading, and after a jump to another place: the picture is faded out, and hundreds of things are
        // created in one frame.
        const sg_buffer temp = sg_make_buffer(&(sg_buffer_desc){
            .usage.copy_src = true,
            .data = { src, size },
            .label = "upload",
        });
        copy(temp, dst, offset, size);
        sg_destroy_buffer(temp);
    }
}

//=== lists ====================================================================
sg_view compute_list_write(compute_list_t* list, const void* data, size_t size) {
    if (list->frame != render_frame_index()) {
        list->frame = render_frame_index();
        list->num = 0;
    }
    assert(list->num < COMPUTE_MAX_LISTS);
    const int i = list->num++;
    if (size > list->sizes[i]) {
        if (list->sizes[i] > 0) {
            sg_destroy_view(list->views[i]);
            sg_destroy_buffer(list->bufs[i]);
        }
        list->sizes[i] = 2 * size;
        list->bufs[i] = sg_make_buffer(&(sg_buffer_desc){
            .usage = { .storage_buffer = true, .write_transient = true },
            .size = list->sizes[i],
            .label = list->label,
        });
        list->views[i] =
            sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = list->bufs[i], .label = list->label });
    }
    sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { data, size }, .dst.buffer = list->bufs[i] });
    return list->views[i];
}

//=== pools ====================================================================
void compute_pool_init(compute_pool_t* pool, int stride, const char* label) {
    *pool = (compute_pool_t){ .stride = stride, .label = label };
}

static void insert_gap(compute_pool_t* pool, int index, compute_gap_t gap) {
    if (pool->num_gaps == pool->cap_gaps) {
        pool->cap_gaps = pool->cap_gaps > 0 ? 2 * pool->cap_gaps : 64;
        pool->gaps = realloc(pool->gaps, (size_t)pool->cap_gaps * sizeof(compute_gap_t));
    }
    memmove(&pool->gaps[index + 1], &pool->gaps[index], (size_t)(pool->num_gaps - index) * sizeof(compute_gap_t));
    pool->gaps[index] = gap;
    pool->num_gaps++;
}

static void remove_gap(compute_pool_t* pool, int index) {
    pool->num_gaps--;
    memmove(&pool->gaps[index], &pool->gaps[index + 1], (size_t)(pool->num_gaps - index) * sizeof(compute_gap_t));
}

void compute_pool_remove(compute_pool_t* pool, int first, int num) {
    int i = 0;
    while (i < pool->num_gaps && pool->gaps[i].first < first) {
        i++;
    }
    insert_gap(pool, i, (compute_gap_t){ first, num });
    // together with its neighbours
    compute_gap_t* gaps = pool->gaps;
    if (i + 1 < pool->num_gaps && first + num == gaps[i + 1].first) {
        gaps[i].num += gaps[i + 1].num;
        remove_gap(pool, i + 1);
    }
    if (i > 0 && gaps[i - 1].first + gaps[i - 1].num == first) {
        gaps[i - 1].num += gaps[i].num;
        remove_gap(pool, i);
    }
}

static void grow(compute_pool_t* pool, int num) {
    const compute_pool_t old = *pool;
    const int added = num > old.size ? num : old.size;
    pool->size = old.size + added;
    pool->buf = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .storage_buffer = true, .copy_src = true, .copy_dst = true },
        .size = (size_t)pool->size * (size_t)pool->stride,
        .label = pool->label,
    });
    pool->view = sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = pool->buf, .label = pool->label });
    if (old.size > 0) {
        copy(old.buf, pool->buf, 0, (size_t)old.size * (size_t)old.stride);
        // With WebGPU, everything from staging buffers is written before all other copies of the frame. This copy would
        // overwrite new data, so the rest of the frame can't use them.
        check_frame();
        state.num = NUM_STAGING;
        sg_destroy_view(old.view);
        sg_destroy_buffer(old.buf);
    }
    compute_pool_remove(pool, old.size, added);
}

int compute_pool_add(compute_pool_t* pool, const void* data, int num) {
    int i = 0;
    while (i < pool->num_gaps && pool->gaps[i].num < num) {
        i++;
    }
    if (i == pool->num_gaps) {
        grow(pool, num);
        // the new gap is always at the end
        i = pool->num_gaps - 1;
    }
    compute_gap_t* gap = &pool->gaps[i];
    const int first = gap->first;
    gap->first += num;
    gap->num -= num;
    if (gap->num == 0) {
        remove_gap(pool, i);
    }
    compute_upload(pool->buf, (size_t)first * (size_t)pool->stride, data, (size_t)num * (size_t)pool->stride);
    return first;
}
