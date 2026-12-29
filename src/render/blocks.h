// LLM maintained
#pragma once
// Many equal pieces of the world with different data, for instance the chunks of the terrain. All of them have the same
// number of vertices and the same triangles. There are two implementations, see "Two versions" in
// docs/spec/rendering.md.
#include "render/render.h"

#define BLOCKS_MAX_ATTRS (4)

typedef struct {
    int max_blocks;
    int num_verts;                  // of one block
    int stride;                     // bytes per vertex
    // The order is the location in the shader, the constants from sokol-shdc aren't needed. They end at the first one
    // without a format.
    struct { int offset; sg_vertex_format format; } attrs[BLOCKS_MAX_ATTRS];
    const uint16_t* indices;        // aren't needed any more after it
    int num_indices;
    const char* label;
} blocks_desc_t;

typedef struct blocks_t blocks_t;

typedef struct {
    int index;                      // 0 to max_blocks-1
    vec4_t params[2];               // 'block' in the shader, see vs_block in common.glsl
} block_draw_t;

blocks_t* blocks_create(const blocks_desc_t* desc);
// Replaces the vertices of a block. Not inside of a pass, and not when the block is drawn in the same frame before it.
void blocks_write(blocks_t* blocks, int index, const void* verts);
// like render_make_pipeline(), but also sets the layout of the vertices
sg_pipeline blocks_make_pipeline(const blocks_t* blocks, render_stage_t stage, const sg_pipeline_desc* desc);
// In the order of the list. The pipeline and the other uniforms must be set before. 'bind' has the textures.
void blocks_draw(blocks_t* blocks, const sg_bindings* bind, const block_draw_t* list, int num);
