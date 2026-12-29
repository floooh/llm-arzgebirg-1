// LLM maintained
#pragma once
// Square tiles of the world with many copies of a small shape in each, for instance the images of distant trees. There
// are two implementations, see "Two versions" in docs/spec/rendering.md.
#include "render/render.h"

// Each copy is described by a struct of this size: a position with 3 floats, 4 integers with 8 bits, and 4 numbers from
// 0 to 1 with 8 bits. See vs_tile in common.glsl. If all of it is 0, the copy must be invisible.
#define TILES_ITEM_SIZE (20)

typedef struct {
    int max_tiles;
    int max_items;                  // copies in one tile
    // The shape has no vertex buffer, the shader calculates its vertices from their number.
    int shape_verts;
    const uint16_t* indices;        // of one shape. Aren't needed any more after it
    int num_indices;
    const char* label;
} tiles_desc_t;

typedef struct tiles_t tiles_t;

typedef struct {
    int index;                      // 0 to max_tiles-1
    // At least this many copies from the start of the tile. The shader must hide the ones which are too many.
    int num;
} tile_draw_t;

tiles_t* tiles_create(const tiles_desc_t* desc);
// Replaces everything in a tile. Not inside of a pass, and not when the tile is drawn in the same frame before it.
void tiles_write(tiles_t* tiles, int index, const void* items, int num);
// like render_make_pipeline(), but also sets the layout of the vertices
sg_pipeline tiles_make_pipeline(const tiles_t* tiles, render_stage_t stage, const sg_pipeline_desc* desc);
// In the order of the list. The pipeline and the uniforms must be set before. 'bind' has the textures.
void tiles_draw(tiles_t* tiles, const sg_bindings* bind, const tile_draw_t* list, int num);
