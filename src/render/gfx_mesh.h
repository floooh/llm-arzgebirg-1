// LLM maintained
#pragma once
// Vertex and index buffer for a mesh from procgen/mesh.h.
#include "sokol_gfx.h"
#include "procgen/mesh.h"

typedef struct {
    sg_buffer vbuf, ibuf;
    int num_indices;
} gfx_mesh_t;

// if a shader has no texture coordinates
#define GFX_MESH_NO_ATTR (-1)

// frees the mesh in memory
gfx_mesh_t gfx_mesh_create(mesh_t* m, const char* label);
void gfx_mesh_destroy(gfx_mesh_t* mesh);
// for pipelines, the buffer slot is always 0
void gfx_mesh_init_layout(sg_vertex_layout_state* layout, int attr_pos, int attr_normal, int attr_uv, int attr_color);
