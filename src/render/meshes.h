// LLM maintained
#pragma once
// Meshes with different shapes but the same kind of vertices, for instance all buildings, or the water. Either they are
// in world space, or each draw is for many copies. There are two implementations, see "Two versions" in
// docs/spec/rendering.md.
#include "render/render.h"

#define MESHES_MAX_ATTRS (4)

typedef struct { int offset; sg_vertex_format format; } mesh_attr_t;

typedef struct {
    int max_meshes;
    int stride;                     // bytes of a vertex
    // The order is the location in the shader. The attributes of the instances come after the others.
    mesh_attr_t attrs[MESHES_MAX_ATTRS];
    // only for copies
    int max_instances;              // in one frame
    int instance_stride;
    mesh_attr_t instance_attrs[MESHES_MAX_ATTRS];
    // Only for the compute version, where meshes are drawn in pieces with this number of triangles. The last piece of a
    // mesh is filled up, so small meshes need small pieces. Larger ones make the lists shorter. 0: 128 triangles
    int piece_triangles;
    const char* label;
} meshes_desc_t;

typedef struct meshes_t meshes_t;

typedef struct {
    int index;                      // 0 to max_meshes-1
    int first, num;                 // indices of the mesh. Both are 0 for all of them, so leave out empty parts
    int first_instance, num_instances;
} mesh_draw_t;

meshes_t* meshes_create(const meshes_desc_t* desc);
bool meshes_has_instances(const meshes_t* meshes);
// Replaces a mesh. Not inside of a pass, and not when the mesh is drawn in the same frame before it.
void meshes_write(meshes_t* meshes, int index, const void* verts, int num_verts, const uint32_t* indices,
                  int num_indices);
// does nothing if the mesh doesn't exist
void meshes_remove(meshes_t* meshes, int index);
// Up to once per frame, before anything is drawn. Replaces all instances.
void meshes_write_instances(meshes_t* meshes, const void* instances, int num);
// like render_make_pipeline(), but also sets the layout of the vertices
sg_pipeline meshes_make_pipeline(const meshes_t* meshes, render_stage_t stage, const sg_pipeline_desc* desc);
// In the order of the list. The pipeline and the uniforms must be set before. 'bind' has the textures. Meshes which
// are empty or don't exist are skipped.
void meshes_draw(meshes_t* meshes, const sg_bindings* bind, const mesh_draw_t* list, int num);
