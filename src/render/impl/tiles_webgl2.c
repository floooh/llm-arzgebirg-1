// LLM maintained
// One instance buffer and one draw call for each tile.
#include <assert.h>
#include <stdlib.h>
#include "render/tiles.h"

struct tiles_t {
    tiles_desc_t desc;          // without the indices
    sg_buffer ibuf;
    sg_buffer* bufs;            // for each tile, the id is 0 when it's empty
};

tiles_t* tiles_create(const tiles_desc_t* desc) {
    tiles_t* res = calloc(1, sizeof(tiles_t));
    res->desc = *desc;
    res->desc.indices = NULL;
    res->ibuf = sg_make_buffer(&(sg_buffer_desc){
        .usage.index_buffer = true,
        .data = { desc->indices, (size_t)desc->num_indices * sizeof(uint16_t) },
        .label = desc->label,
    });
    res->bufs = calloc((size_t)desc->max_tiles, sizeof(sg_buffer));
    return res;
}

void tiles_write(tiles_t* tiles, int index, const void* items, int num) {
    assert(index >= 0 && index < tiles->desc.max_tiles && num <= tiles->desc.max_items);
    sg_buffer* buf = &tiles->bufs[index];
    if (buf->id != SG_INVALID_ID) {
        sg_destroy_buffer(*buf);
        *buf = (sg_buffer){ 0 };
    }
    if (num > 0) {
        *buf = sg_make_buffer(&(sg_buffer_desc){
            .data = { items, (size_t)num * TILES_ITEM_SIZE },
            .label = tiles->desc.label,
        });
    }
}

sg_pipeline tiles_make_pipeline(const tiles_t* tiles, render_stage_t stage, const sg_pipeline_desc* desc) {
    (void)tiles;
    sg_pipeline_desc res = *desc;
    res.index_type = SG_INDEXTYPE_UINT16;
    // the index is the location in vs_tile
    res.layout = (sg_vertex_layout_state){
        .buffers[0] = { .stride = TILES_ITEM_SIZE, .step_func = SG_VERTEXSTEP_PER_INSTANCE },
        .attrs = {
            [0] = { .offset = 0, .format = SG_VERTEXFORMAT_FLOAT3 },
            [1] = { .offset = 12, .format = SG_VERTEXFORMAT_UBYTE4 },
            [2] = { .offset = 16, .format = SG_VERTEXFORMAT_UBYTE4N },
        },
    };
    return render_make_pipeline(stage, &res);
}

void tiles_draw(tiles_t* tiles, const sg_bindings* bind, const tile_draw_t* list, int num) {
    sg_bindings tile_bind = *bind;
    tile_bind.index_buffer = tiles->ibuf;
    for (int i = 0; i < num; i++) {
        tile_bind.vertex_buffers[0] = tiles->bufs[list[i].index];
        sg_apply_bindings(&tile_bind);
        sg_draw(0, tiles->desc.num_indices, list[i].num);
    }
}
