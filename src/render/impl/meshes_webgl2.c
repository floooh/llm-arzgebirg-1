// LLM maintained
// Each mesh has its own buffers. Parts which follow each other are in one draw call.
#include <assert.h>
#include <stdlib.h>
#include "render/meshes.h"
#include "gfx/gfx_mesh.h"

struct meshes_t {
    meshes_desc_t desc;
    gfx_mesh_t* items;
};

meshes_t* meshes_create(const meshes_desc_t* desc) {
    meshes_t* res = calloc(1, sizeof(meshes_t));
    res->desc = *desc;
    res->items = calloc((size_t)desc->max_meshes, sizeof(gfx_mesh_t));
    return res;
}

void meshes_write(meshes_t* meshes, int index, const void* verts, int num_verts, const uint32_t* indices,
                  int num_indices) {
    assert(index >= 0 && index < meshes->desc.max_meshes);
    assert(num_verts <= meshes->desc.max_verts && num_indices <= meshes->desc.max_indices);
    gfx_mesh_destroy(&meshes->items[index]);
    meshes->items[index] = gfx_mesh_create(&(gfx_mesh_desc_t){
        .verts = verts,
        .verts_size = (size_t)num_verts * (size_t)meshes->desc.stride,
        .indices = indices,
        .num_indices = num_indices,
        .label = meshes->desc.label,
    });
}

sg_pipeline meshes_make_pipeline(const meshes_t* meshes, render_stage_t stage, const sg_pipeline_desc* desc) {
    sg_pipeline_desc res = *desc;
    res.index_type = SG_INDEXTYPE_UINT32;
    res.layout.buffers[0].stride = meshes->desc.stride;
    for (int i = 0; i < MESHES_MAX_ATTRS && meshes->desc.attrs[i].format != SG_VERTEXFORMAT_INVALID; i++) {
        res.layout.attrs[i] = (sg_vertex_attr_state){
            .offset = meshes->desc.attrs[i].offset,
            .format = meshes->desc.attrs[i].format,
        };
    }
    return render_make_pipeline(stage, &res);
}

void meshes_draw(meshes_t* meshes, const sg_bindings* bind, const mesh_draw_t* list, int num) {
    sg_bindings mesh_bind = *bind;
    int bound = -1;
    for (int i = 0; i < num;) {
        const mesh_draw_t* d = &list[i];
        int end = d->first;
        for (; i < num && list[i].index == d->index && list[i].first == end; i++) {
            end += list[i].num;
        }
        if (d->index != bound) {
            bound = d->index;
            mesh_bind.vertex_buffers[0] = meshes->items[bound].vbuf;
            mesh_bind.index_buffer = meshes->items[bound].ibuf;
            sg_apply_bindings(&mesh_bind);
        }
        sg_draw(d->first, end - d->first, 1);
    }
}
