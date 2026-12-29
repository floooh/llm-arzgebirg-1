// LLM maintained
#pragma once
// Vertex and index buffer of a mesh, with vertices in any format.
#include <stddef.h>
#include <stdint.h>
#include "sokol_gfx.h"

typedef struct {
    const void* verts;          // vertices and indices aren't needed any more after it
    size_t verts_size;          // in bytes
    const uint32_t* indices;
    int num_indices;            // 0: an empty mesh, without buffers
    const char* label;
} gfx_mesh_desc_t;

typedef struct {
    sg_buffer vbuf, ibuf;
    int num_indices;
} gfx_mesh_t;

gfx_mesh_t gfx_mesh_create(const gfx_mesh_desc_t* desc);
// does nothing if the mesh is empty
void gfx_mesh_destroy(gfx_mesh_t* mesh);
