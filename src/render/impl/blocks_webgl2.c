// LLM maintained
// One vertex buffer and one draw call for each block.
#include <assert.h>
#include <stdlib.h>
#include "render/blocks.h"

#define UB_BLOCK_PARAMS (2)     // in common.glsl

struct blocks_t {
    blocks_desc_t desc;         // without the indices
    sg_buffer ibuf;
    sg_buffer* bufs;            // for each block, the id is 0 when nothing has been written
};

blocks_t* blocks_create(const blocks_desc_t* desc) {
    blocks_t* res = calloc(1, sizeof(blocks_t));
    res->desc = *desc;
    res->desc.indices = NULL;
    res->ibuf = sg_make_buffer(&(sg_buffer_desc){
        .usage.index_buffer = true,
        .data = { desc->indices, (size_t)desc->num_indices * sizeof(uint16_t) },
        .label = desc->label,
    });
    res->bufs = calloc((size_t)desc->max_blocks, sizeof(sg_buffer));
    return res;
}

void blocks_write(blocks_t* blocks, int index, const void* verts) {
    assert(index >= 0 && index < blocks->desc.max_blocks);
    sg_buffer* buf = &blocks->bufs[index];
    if (buf->id != SG_INVALID_ID) {
        sg_destroy_buffer(*buf);
    }
    *buf = sg_make_buffer(&(sg_buffer_desc){
        .data = { verts, (size_t)blocks->desc.num_verts * (size_t)blocks->desc.stride },
        .label = blocks->desc.label,
    });
}

sg_pipeline blocks_make_pipeline(const blocks_t* blocks, render_stage_t stage, const sg_pipeline_desc* desc) {
    sg_pipeline_desc res = *desc;
    res.index_type = SG_INDEXTYPE_UINT16;
    res.layout.buffers[0].stride = blocks->desc.stride;
    for (int i = 0; i < BLOCKS_MAX_ATTRS && blocks->desc.attrs[i].format != SG_VERTEXFORMAT_INVALID; i++) {
        res.layout.attrs[i] = (sg_vertex_attr_state){
            .offset = blocks->desc.attrs[i].offset,
            .format = blocks->desc.attrs[i].format,
        };
    }
    return render_make_pipeline(stage, &res);
}

void blocks_draw(const blocks_t* blocks, const sg_bindings* bind, const block_draw_t* list, int num) {
    sg_bindings block_bind = *bind;
    block_bind.index_buffer = blocks->ibuf;
    for (int i = 0; i < num; i++) {
        block_bind.vertex_buffers[0] = blocks->bufs[list[i].index];
        sg_apply_bindings(&block_bind);
        sg_apply_uniforms(UB_BLOCK_PARAMS, &SG_RANGE(list[i].params));
        sg_draw(0, blocks->desc.num_indices, 1);
    }
}
