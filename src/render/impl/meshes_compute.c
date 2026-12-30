// LLM maintained
// All vertices are in one storage buffer, and all indices in another one. Each list is one instanced draw call. An
// instance is a "piece" with a fixed number of triangles, because all instances have the same number of vertices.
#include <assert.h>
#include <stdlib.h>
#include "render/impl/meshes_internal.h"
#include "render/impl/compute_buffers.h"

// in common.glsl
#define VIEW_MESH_LIST (16)
#define VIEW_MESH_VERTS (17)
#define VIEW_MESH_INDICES (18)
#define VIEW_MESH_INSTANCES (19)

#define DEFAULT_PIECE_TRIANGLES (128)

typedef struct { int first_vertex, num_verts, first_index, num_indices; } item_t;

// mesh_piece_t in common.glsl
typedef struct { uint32_t first_index, num_indices, first_vertex, instance; } piece_t;

struct meshes_t {
    meshes_desc_t desc;
    item_t* items;
    compute_pool_t verts, indices;
    sg_buffer instances;
    sg_view instances_view;
    compute_list_t list;
    piece_t* pieces;            // for one list
    int cap_pieces;
    int piece_size;             // indices
};

meshes_t* meshes_create(const meshes_desc_t* desc) {
    meshes_t* res = calloc(1, sizeof(meshes_t));
    res->desc = *desc;
    res->piece_size = 3 * (desc->piece_triangles > 0 ? desc->piece_triangles : DEFAULT_PIECE_TRIANGLES);
    res->items = calloc((size_t)desc->max_meshes, sizeof(item_t));
    compute_pool_init(&res->verts, desc->stride, desc->label);
    compute_pool_init(&res->indices, sizeof(uint32_t), desc->label);
    res->list.label = "mesh-list";
    if (desc->max_instances > 0) {
        res->instances = sg_make_buffer(&(sg_buffer_desc){
            .usage = { .storage_buffer = true, .write_transient = true },
            .size = (size_t)desc->max_instances * (size_t)desc->instance_stride,
            .label = desc->label,
        });
        res->instances_view =
            sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = res->instances, .label = desc->label });
    }
    return res;
}

bool meshes_has_instances(const meshes_t* meshes) {
    return meshes->desc.max_instances > 0;
}

void meshes_remove(meshes_t* meshes, int index) {
    assert(index >= 0 && index < meshes->desc.max_meshes);
    item_t* item = &meshes->items[index];
    if (item->num_indices > 0) {
        compute_pool_remove(&meshes->verts, item->first_vertex, item->num_verts);
        compute_pool_remove(&meshes->indices, item->first_index, item->num_indices);
    }
    *item = (item_t){ 0 };
}

void meshes_write(meshes_t* meshes, int index, const void* verts, int num_verts, const uint32_t* indices,
                  int num_indices) {
    meshes_remove(meshes, index);
    if (num_indices > 0) {
        meshes->items[index] = (item_t){
            .first_vertex = compute_pool_add(&meshes->verts, verts, num_verts),
            .num_verts = num_verts,
            .first_index = compute_pool_add(&meshes->indices, indices, num_indices),
            .num_indices = num_indices,
        };
    }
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

sg_pipeline meshes_make_pipeline(const meshes_t* meshes, render_stage_t stage, const sg_pipeline_desc* desc) {
    (void)meshes;
    // the shader reads indices, vertices and instances itself
    return render_make_pipeline(stage, desc);
}

// one copy of a mesh
static int add_pieces(meshes_t* meshes, int count, const item_t* item, int first, int num, int instance) {
    const int size = meshes->piece_size;
    const int end = count + (num + size - 1) / size;
    if (end > meshes->cap_pieces) {
        meshes->cap_pieces = 2 * end;
        meshes->pieces = realloc(meshes->pieces, (size_t)meshes->cap_pieces * sizeof(piece_t));
    }
    for (int k = 0; k < num; k += size) {
        meshes->pieces[count++] = (piece_t){
            .first_index = (uint32_t)(item->first_index + first + k),
            .num_indices = (uint32_t)(num - k < size ? num - k : size),
            .first_vertex = (uint32_t)item->first_vertex,
            .instance = (uint32_t)instance,
        };
    }
    return count;
}

void meshes_draw(meshes_t* meshes, const sg_bindings* bind, const mesh_draw_t* list, int num) {
    int count = 0;
    for (int i = 0; i < num;) {
        const mesh_draw_t d = meshes_next(list, num, &i);
        const item_t* item = &meshes->items[d.index];
        const int num_indices = d.num > 0 ? d.num : item->num_indices;
        const int num_instances = meshes_has_instances(meshes) ? d.num_instances : 1;
        for (int k = 0; k < num_instances && item->num_indices > 0; k++) {
            count = add_pieces(meshes, count, item, d.first, num_indices, d.first_instance + k);
        }
    }
    if (count == 0) {
        return;
    }
    sg_bindings list_bind = *bind;
    list_bind.views[VIEW_MESH_LIST] =
        compute_list_write(&meshes->list, meshes->pieces, (size_t)count * sizeof(piece_t));
    list_bind.views[VIEW_MESH_VERTS] = meshes->verts.view;
    list_bind.views[VIEW_MESH_INDICES] = meshes->indices.view;
    list_bind.views[VIEW_MESH_INSTANCES] = meshes->instances_view;
    sg_apply_bindings(&list_bind);
    sg_draw(0, meshes->piece_size, count);
}
