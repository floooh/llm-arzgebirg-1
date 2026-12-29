// LLM maintained
#include <stddef.h>
#include "render/gfx_mesh.h"

gfx_mesh_t gfx_mesh_create(mesh_t* m, const char* label) {
    gfx_mesh_t res = { .num_indices = m->num_indices };
    if (m->num_indices > 0) {
        res.vbuf = sg_make_buffer(&(sg_buffer_desc){
            .data = { m->verts, (size_t)m->num_verts * sizeof(vertex_t) },
            .label = label,
        });
        res.ibuf = sg_make_buffer(&(sg_buffer_desc){
            .usage.index_buffer = true,
            .data = { m->indices, (size_t)m->num_indices * sizeof(uint32_t) },
            .label = label,
        });
    }
    mesh_free(m);
    return res;
}

void gfx_mesh_destroy(gfx_mesh_t* mesh) {
    if (mesh->num_indices > 0) {
        sg_destroy_buffer(mesh->vbuf);
        sg_destroy_buffer(mesh->ibuf);
    }
    *mesh = (gfx_mesh_t){ 0 };
}

void gfx_mesh_init_layout(sg_vertex_layout_state* layout, int attr_pos, int attr_normal, int attr_uv, int attr_color) {
    layout->buffers[0].stride = sizeof(vertex_t);
    layout->attrs[attr_pos] =
        (sg_vertex_attr_state){ .offset = offsetof(vertex_t, pos), .format = SG_VERTEXFORMAT_FLOAT3 };
    layout->attrs[attr_normal] =
        (sg_vertex_attr_state){ .offset = offsetof(vertex_t, normal), .format = SG_VERTEXFORMAT_BYTE4N };
    if (attr_uv != GFX_MESH_NO_ATTR) {
        layout->attrs[attr_uv] =
            (sg_vertex_attr_state){ .offset = offsetof(vertex_t, uv), .format = SG_VERTEXFORMAT_FLOAT2 };
    }
    layout->attrs[attr_color] =
        (sg_vertex_attr_state){ .offset = offsetof(vertex_t, color), .format = SG_VERTEXFORMAT_UBYTE4N };
}
