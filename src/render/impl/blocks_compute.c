// LLM maintained
// The vertices of all blocks are in one storage buffer, and each list is one instanced draw call.
#include <assert.h>
#include <stdlib.h>
#include "render/blocks.h"
#include "render/impl/compute_buffers.h"

// in common.glsl
#define VIEW_BLOCK_LIST (16)
#define VIEW_BLOCK_VERTS (17)

// block_item_t in common.glsl
typedef struct {
    vec4_t params[2];
    uint32_t first_vertex, pad[3];
} item_t;

struct blocks_t {
    blocks_desc_t desc;         // without the indices
    sg_buffer ibuf, verts;
    sg_view verts_view;
    compute_list_t list;
    item_t* items;              // for one list
};

static size_t block_size(const blocks_t* blocks) {
    return (size_t)blocks->desc.num_verts * (size_t)blocks->desc.stride;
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
    compute_list_init(&res->list, (size_t)desc->max_blocks * sizeof(item_t), "block-list");
    res->items = malloc((size_t)desc->max_blocks * sizeof(item_t));
    return res;
}

void blocks_write(blocks_t* blocks, int index, const void* verts) {
    assert(index >= 0 && index < blocks->desc.max_blocks);
    compute_upload(blocks->verts, (size_t)index * block_size(blocks), verts, block_size(blocks));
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
    assert(num <= blocks->desc.max_blocks);
    for (int i = 0; i < num; i++) {
        blocks->items[i] = (item_t){
            .params = { list[i].params[0], list[i].params[1] },
            .first_vertex = (uint32_t)(list[i].index * blocks->desc.num_verts),
        };
    }
    sg_bindings list_bind = *bind;
    list_bind.index_buffer = blocks->ibuf;
    list_bind.views[VIEW_BLOCK_LIST] = compute_list_write(&blocks->list, blocks->items, (size_t)num * sizeof(item_t));
    list_bind.views[VIEW_BLOCK_VERTS] = blocks->verts_view;
    sg_apply_bindings(&list_bind);
    sg_draw(0, blocks->desc.num_indices, num);
}
