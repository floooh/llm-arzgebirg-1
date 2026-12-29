// LLM maintained
// Vertices and indices are in storage buffers, with the same space for each mesh. Each list is one instanced draw call.
// An instance is a "piece" with a fixed number of triangles, because all instances have the same number of vertices.
#include <assert.h>
#include <stdlib.h>
#include "render/meshes.h"
#include "render/impl/compute_buffers.h"

// in common.glsl
#define VIEW_MESH_LIST (16)
#define VIEW_MESH_VERTS (17)
#define VIEW_MESH_INDICES (18)

#define PIECE (32 * 3)          // indices

// mesh_piece_t in common.glsl
typedef struct {
    uint32_t first_index, num_indices, first_vertex, pad;
} piece_t;

struct meshes_t {
    meshes_desc_t desc;
    sg_buffer verts, indices;
    sg_view verts_view, indices_view;
    compute_list_t list;
    int max_pieces;
    piece_t* pieces;            // for one list
};

meshes_t* meshes_create(const meshes_desc_t* desc) {
    meshes_t* res = calloc(1, sizeof(meshes_t));
    res->desc = *desc;
    res->verts = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .storage_buffer = true, .copy_dst = true },
        .size = (size_t)desc->max_meshes * (size_t)desc->max_verts * (size_t)desc->stride,
        .label = desc->label,
    });
    res->verts_view = sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = res->verts, .label = desc->label });
    res->indices = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .storage_buffer = true, .copy_dst = true },
        .size = (size_t)desc->max_meshes * (size_t)desc->max_indices * sizeof(uint32_t),
        .label = desc->label,
    });
    res->indices_view = sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = res->indices, .label = desc->label });
    // the last piece of each draw can be incomplete
    res->max_pieces = desc->max_meshes * desc->max_indices / PIECE + desc->max_draws;
    compute_list_init(&res->list, (size_t)res->max_pieces * sizeof(piece_t), "mesh-list");
    res->pieces = malloc((size_t)res->max_pieces * sizeof(piece_t));
    return res;
}

void meshes_write(meshes_t* meshes, int index, const void* verts, int num_verts, const uint32_t* indices,
                  int num_indices) {
    const meshes_desc_t* desc = &meshes->desc;
    assert(index >= 0 && index < desc->max_meshes);
    assert(num_verts <= desc->max_verts && num_indices <= desc->max_indices);
    if (num_indices == 0) {
        return;
    }
    const size_t vertex = (size_t)index * (size_t)desc->max_verts, first = (size_t)index * (size_t)desc->max_indices;
    const size_t stride = (size_t)desc->stride;
    compute_upload(meshes->verts, vertex * stride, verts, (size_t)num_verts * stride);
    compute_upload(meshes->indices, first * sizeof(uint32_t), indices, (size_t)num_indices * sizeof(uint32_t));
}

sg_pipeline meshes_make_pipeline(const meshes_t* meshes, render_stage_t stage, const sg_pipeline_desc* desc) {
    (void)meshes;
    // the shader reads indices and vertices itself
    return render_make_pipeline(stage, desc);
}

void meshes_draw(meshes_t* meshes, const sg_bindings* bind, const mesh_draw_t* list, int num) {
    int count = 0;
    for (int i = 0; i < num; i++) {
        const mesh_draw_t* d = &list[i];
        const int first = d->index * meshes->desc.max_indices + d->first;
        for (int k = 0; k < d->num; k += PIECE) {
            assert(count < meshes->max_pieces);
            meshes->pieces[count++] = (piece_t){
                .first_index = (uint32_t)(first + k),
                .num_indices = (uint32_t)(d->num - k < PIECE ? d->num - k : PIECE),
                .first_vertex = (uint32_t)(d->index * meshes->desc.max_verts),
            };
        }
    }
    if (count == 0) {
        return;
    }
    sg_bindings list_bind = *bind;
    list_bind.views[VIEW_MESH_LIST] =
        compute_list_write(&meshes->list, meshes->pieces, (size_t)count * sizeof(piece_t));
    list_bind.views[VIEW_MESH_VERTS] = meshes->verts_view;
    list_bind.views[VIEW_MESH_INDICES] = meshes->indices_view;
    sg_apply_bindings(&list_bind);
    sg_draw(0, PIECE, count);
}
