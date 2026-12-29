// LLM maintained
#pragma once
// Meshes with different shapes but the same kind of vertices, of which only parts are drawn, for instance the water.
// There are two implementations, see "Two versions" in docs/spec/rendering.md.
#include "render/render.h"

#define MESHES_MAX_ATTRS (4)

typedef struct {
    int max_meshes;
    int max_verts, max_indices;     // of one mesh
    int max_draws;                  // items in the list of meshes_draw()
    int stride;                     // bytes of a vertex
    // the order is the location in the shader
    struct { int offset; sg_vertex_format format; } attrs[MESHES_MAX_ATTRS];
    const char* label;
} meshes_desc_t;

typedef struct meshes_t meshes_t;

typedef struct {
    int index;                      // 0 to max_meshes-1
    int first, num;                 // indices of the mesh
} mesh_draw_t;

meshes_t* meshes_create(const meshes_desc_t* desc);
// Replaces a mesh. Not inside of a pass, and not when the mesh is drawn in the same frame before it.
void meshes_write(meshes_t* meshes, int index, const void* verts, int num_verts, const uint32_t* indices,
                  int num_indices);
// like render_make_pipeline(), but also sets the layout of the vertices
sg_pipeline meshes_make_pipeline(const meshes_t* meshes, render_stage_t stage, const sg_pipeline_desc* desc);
// In the order of the list. The pipeline and the uniforms must be set before. 'bind' has the textures.
void meshes_draw(meshes_t* meshes, const sg_bindings* bind, const mesh_draw_t* list, int num);
