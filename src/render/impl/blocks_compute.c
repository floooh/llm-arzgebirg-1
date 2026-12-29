// LLM maintained
// The vertices of all blocks are in one storage buffer, and each list is one instanced draw call.
#include <assert.h>
#include <stdlib.h>
#include "render/blocks.h"
#include "render/impl/render_internal.h"

// in common.glsl
#define VIEW_BLOCK_LIST (16)
#define VIEW_BLOCK_VERTS (17)

// A buffer can only be written once per frame when it's used in between, so there are several.
#define MAX_LISTS (4)           // calls of blocks_draw() in one frame
#define NUM_STAGING (8)         // enough for a normal frame, see blocks_write()

// block_item_t in common.glsl
typedef struct {
    vec4_t params[2];
    uint32_t first_vertex, pad[3];
} item_t;

struct blocks_t {
    blocks_desc_t desc;         // without the indices
    sg_buffer ibuf, verts;
    sg_view verts_view;
    sg_buffer staging[NUM_STAGING], lists[MAX_LISTS];
    sg_view list_views[MAX_LISTS];
    item_t* items;              // for one list
    int num_writes, num_lists;  // in this frame
    uint32_t frame;
};

static size_t block_size(const blocks_t* blocks) {
    return (size_t)blocks->desc.num_verts * (size_t)blocks->desc.stride;
}

static void begin_frame(blocks_t* blocks) {
    if (blocks->frame != render_frame_index()) {
        blocks->frame = render_frame_index();
        blocks->num_writes = blocks->num_lists = 0;
    }
}

blocks_t* blocks_create(const blocks_desc_t* desc) {
    blocks_t* res = calloc(1, sizeof(blocks_t));
    res->desc = *desc;
    res->desc.indices = NULL;
    res->ibuf = sg_make_buffer(&(sg_buffer_desc){
        .usage.index_buffer = true,
        .data = { desc->indices, (size_t)desc->num_indices * sizeof(uint16_t) },
        .label = desc->label,
    });
    res->verts = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .storage_buffer = true, .copy_dst = true },
        .size = (size_t)desc->max_blocks * block_size(res),
        .label = desc->label,
    });
    res->verts_view = sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = res->verts, .label = desc->label });
    for (int i = 0; i < NUM_STAGING; i++) {
        res->staging[i] = sg_make_buffer(&(sg_buffer_desc){
            .usage = { .staging_buffer = true, .write_transient = true, .copy_src = true },
            .size = block_size(res),
            .label = "block-staging",
        });
    }
    for (int i = 0; i < MAX_LISTS; i++) {
        res->lists[i] = sg_make_buffer(&(sg_buffer_desc){
            .usage = { .storage_buffer = true, .write_transient = true },
            .size = (size_t)desc->max_blocks * sizeof(item_t),
            .label = "block-list",
        });
        res->list_views[i] = sg_make_view(&(sg_view_desc){
            .storage_buffer.buffer = res->lists[i],
            .label = "block-list",
        });
    }
    res->items = malloc((size_t)desc->max_blocks * sizeof(item_t));
    return res;
}

static void copy_block(blocks_t* blocks, int index, sg_buffer src) {
    const size_t size = block_size(blocks);
    sg_copy_buffer_to_buffer(&(sg_copy_buffer_to_buffer_desc){
        .src.buffer = src,
        .dst = { .buffer = blocks->verts, .offset = (size_t)index * size },
        .size = size,
    });
}

void blocks_write(blocks_t* blocks, int index, const void* verts) {
    assert(index >= 0 && index < blocks->desc.max_blocks);
    begin_frame(blocks);
    const sg_range data = { verts, block_size(blocks) };
    if (blocks->num_writes < NUM_STAGING) {
        const sg_buffer src = blocks->staging[blocks->num_writes++];
        sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = data, .dst.buffer = src });
        copy_block(blocks, index, src);
    } else {
        // only after a jump to another place: the picture is faded out, and hundreds of blocks are created in one frame
        const sg_buffer src = sg_make_buffer(&(sg_buffer_desc){
            .usage.copy_src = true,
            .data = data,
            .label = "block-upload",
        });
        copy_block(blocks, index, src);
        sg_destroy_buffer(src);
    }
}

sg_pipeline blocks_make_pipeline(const blocks_t* blocks, render_stage_t stage, const sg_pipeline_desc* desc) {
    (void)blocks;
    // the shader reads the vertices itself
    sg_pipeline_desc res = *desc;
    res.index_type = SG_INDEXTYPE_UINT16;
    return render_make_pipeline(stage, &res);
}

void blocks_draw(blocks_t* blocks, const sg_bindings* bind, const block_draw_t* list, int num) {
    if (num == 0) {
        return;
    }
    begin_frame(blocks);
    assert(num <= blocks->desc.max_blocks && blocks->num_lists < MAX_LISTS);
    for (int i = 0; i < num; i++) {
        blocks->items[i] = (item_t){
            .params = { list[i].params[0], list[i].params[1] },
            .first_vertex = (uint32_t)(list[i].index * blocks->desc.num_verts),
        };
    }
    const int list_index = blocks->num_lists++;
    sg_write_buffer_transient(&(sg_write_buffer_desc){
        .src.data = { blocks->items, (size_t)num * sizeof(item_t) },
        .dst.buffer = blocks->lists[list_index],
    });
    sg_bindings list_bind = *bind;
    list_bind.index_buffer = blocks->ibuf;
    list_bind.views[VIEW_BLOCK_LIST] = blocks->list_views[list_index];
    list_bind.views[VIEW_BLOCK_VERTS] = blocks->verts_view;
    sg_apply_bindings(&list_bind);
    sg_draw(0, blocks->desc.num_indices, num);
}
