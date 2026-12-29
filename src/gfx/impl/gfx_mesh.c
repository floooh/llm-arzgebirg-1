// LLM maintained
#include "gfx/gfx_mesh.h"

gfx_mesh_t gfx_mesh_create(const gfx_mesh_desc_t* desc) {
    gfx_mesh_t res = { .num_indices = desc->num_indices };
    if (desc->num_indices > 0) {
        res.vbuf = sg_make_buffer(&(sg_buffer_desc){
            .data = { desc->verts, desc->verts_size },
            .label = desc->label,
        });
        res.ibuf = sg_make_buffer(&(sg_buffer_desc){
            .usage.index_buffer = true,
            .data = { desc->indices, (size_t)desc->num_indices * sizeof(uint32_t) },
            .label = desc->label,
        });
    }
    return res;
}

void gfx_mesh_destroy(gfx_mesh_t* mesh) {
    if (mesh->num_indices > 0) {
        sg_destroy_buffer(mesh->vbuf);
        sg_destroy_buffer(mesh->ibuf);
    }
    *mesh = (gfx_mesh_t){ 0 };
}
