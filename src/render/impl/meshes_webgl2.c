// LLM maintained
// Each mesh has its own buffers. Parts which follow each other are in one draw call.
#include <assert.h>
#include <stdlib.h>
#include "render/impl/meshes_internal.h"
#include "gfx/gfx_mesh.h"

struct meshes_t {
    meshes_desc_t desc;
    gfx_mesh_t* items;
    sg_buffer instances;
};

meshes_t* meshes_create(const meshes_desc_t* desc) {
    meshes_t* res = calloc(1, sizeof(meshes_t));
    res->desc = *desc;
    res->items = calloc((size_t)desc->max_meshes, sizeof(gfx_mesh_t));
    if (desc->max_instances > 0) {
        res->instances = sg_make_buffer(&(sg_buffer_desc){
            .usage.write_transient = true,
            .size = (size_t)desc->max_instances * (size_t)desc->instance_stride,
            .label = desc->label,
        });
    }
    return res;
}

bool meshes_has_instances(const meshes_t* meshes) {
    return meshes->desc.max_instances > 0;
}

void meshes_write(meshes_t* meshes, int index, const void* verts, int num_verts, const uint32_t* indices,
                  int num_indices) {
    assert(index >= 0 && index < meshes->desc.max_meshes);
    gfx_mesh_destroy(&meshes->items[index]);
    meshes->items[index] = gfx_mesh_create(&(gfx_mesh_desc_t){
        .verts = verts,
        .verts_size = (size_t)num_verts * (size_t)meshes->desc.stride,
        .indices = indices,
        .num_indices = num_indices,
        .label = meshes->desc.label,
    });
}

void meshes_remove(meshes_t* meshes, int index) {
    assert(index >= 0 && index < meshes->desc.max_meshes);
    gfx_mesh_destroy(&meshes->items[index]);
}

void meshes_write_instances(meshes_t* meshes, const void* instances, int num) {
    assert(num <= meshes->desc.max_instances);
    if (num > 0) {
        sg_write_buffer_transient(&(sg_write_buffer_desc){
            .src.data = { instances, (size_t)num * (size_t)meshes->desc.instance_stride },
            .dst.buffer = meshes->instances,
        });
    }
}

static int add_attrs(sg_vertex_layout_state* layout, const mesh_attr_t* attrs, int buffer, int location) {
    for (int i = 0; i < MESHES_MAX_ATTRS && attrs[i].format != SG_VERTEXFORMAT_INVALID; i++) {
        layout->attrs[location++] = (sg_vertex_attr_state){
            .buffer_index = buffer,
            .offset = attrs[i].offset,
            .format = attrs[i].format,
        };
    }
    return location;
}

sg_pipeline meshes_make_pipeline(const meshes_t* meshes, render_stage_t stage, const sg_pipeline_desc* desc) {
    sg_pipeline_desc res = *desc;
    res.index_type = SG_INDEXTYPE_UINT32;
    res.layout.buffers[0].stride = meshes->desc.stride;
    const int num = add_attrs(&res.layout, meshes->desc.attrs, 0, 0);
    if (meshes_has_instances(meshes)) {
        res.layout.buffers[1] = (sg_vertex_buffer_layout_state){
            .stride = meshes->desc.instance_stride,
            .step_func = SG_VERTEXSTEP_PER_INSTANCE,
        };
        add_attrs(&res.layout, meshes->desc.instance_attrs, 1, num);
    }
    return render_make_pipeline(stage, &res);
}

void meshes_draw(meshes_t* meshes, const sg_bindings* bind, const mesh_draw_t* list, int num) {
    const bool has_instances = meshes_has_instances(meshes);
    sg_bindings mesh_bind = *bind;
    mesh_bind.vertex_buffers[1] = meshes->instances;
    int bound = -1;
    for (int i = 0; i < num;) {
        const mesh_draw_t d = meshes_next(list, num, &i);
        const gfx_mesh_t* mesh = &meshes->items[d.index];
        if (mesh->num_indices == 0 || (has_instances && d.num_instances == 0)) {
            continue;
        }
        if (d.index != bound || has_instances) {
            bound = d.index;
            mesh_bind.vertex_buffers[0] = mesh->vbuf;
            mesh_bind.vertex_buffer_offsets[1] = d.first_instance * meshes->desc.instance_stride;
            mesh_bind.index_buffer = mesh->ibuf;
            sg_apply_bindings(&mesh_bind);
        }
        sg_draw(d.first, d.num > 0 ? d.num : mesh->num_indices, has_instances ? d.num_instances : 1);
    }
}
