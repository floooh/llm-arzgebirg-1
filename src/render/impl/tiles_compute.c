// LLM maintained
// All tiles are in one storage buffer, and each list is one instanced draw call. An instance is a "page" with a fixed
// number of copies, because all instances have the same number of vertices.
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "render/tiles.h"
#include "render/impl/compute_buffers.h"

// in common.glsl
#define VIEW_TILE_LIST (16)
#define VIEW_TILE_ITEMS (17)

#define PAGE (64)

struct tiles_t {
    tiles_desc_t desc;          // without the indices
    int max_pages;              // of one tile
    sg_buffer ibuf, items;
    sg_view items_view;
    compute_list_t list;
    uint32_t* pages;            // for one list: the first item of each page
    uint8_t* tile;              // for tiles_write()
};

tiles_t* tiles_create(const tiles_desc_t* desc) {
    tiles_t* res = calloc(1, sizeof(tiles_t));
    res->desc = *desc;
    res->desc.indices = NULL;
    res->max_pages = (desc->max_items + PAGE - 1) / PAGE;
    // the same shape for each copy in a page
    const int num_indices = PAGE * desc->num_indices;
    uint16_t* indices = malloc((size_t)num_indices * sizeof(uint16_t));
    assert(PAGE * desc->shape_verts <= UINT16_MAX);
    for (int i = 0; i < num_indices; i++) {
        const int copy = i / desc->num_indices;
        indices[i] = (uint16_t)(copy * desc->shape_verts + desc->indices[i % desc->num_indices]);
    }
    res->ibuf = sg_make_buffer(&(sg_buffer_desc){
        .usage.index_buffer = true,
        .data = { indices, (size_t)num_indices * sizeof(uint16_t) },
        .label = desc->label,
    });
    free(indices);
    const size_t num_pages = (size_t)(desc->max_tiles * res->max_pages);
    res->items = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .storage_buffer = true, .copy_dst = true },
        .size = num_pages * PAGE * TILES_ITEM_SIZE,
        .label = desc->label,
    });
    res->items_view = sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = res->items, .label = desc->label });
    compute_list_init(&res->list, num_pages * sizeof(uint32_t), "tile-list");
    res->pages = malloc(num_pages * sizeof(uint32_t));
    res->tile = malloc((size_t)res->max_pages * PAGE * TILES_ITEM_SIZE);
    return res;
}

static int num_pages(int num_items) {
    return (num_items + PAGE - 1) / PAGE;
}

void tiles_write(tiles_t* tiles, int index, const void* items, int num) {
    assert(index >= 0 && index < tiles->desc.max_tiles && num <= tiles->desc.max_items);
    if (num == 0) {
        return;
    }
    // the rest of the last page is invisible
    const size_t used = (size_t)num * TILES_ITEM_SIZE, size = (size_t)(num_pages(num) * PAGE) * TILES_ITEM_SIZE;
    memcpy(tiles->tile, items, used);
    memset(tiles->tile + used, 0, size - used);
    const size_t offset = (size_t)(index * tiles->max_pages * PAGE) * TILES_ITEM_SIZE;
    compute_upload(tiles->items, offset, tiles->tile, size);
}

sg_pipeline tiles_make_pipeline(const tiles_t* tiles, render_stage_t stage, const sg_pipeline_desc* desc) {
    (void)tiles;
    // the shader reads the items itself
    sg_pipeline_desc res = *desc;
    res.index_type = SG_INDEXTYPE_UINT16;
    return render_make_pipeline(stage, &res);
}

void tiles_draw(tiles_t* tiles, const sg_bindings* bind, const tile_draw_t* list, int num) {
    int count = 0;
    for (int i = 0; i < num; i++) {
        const int first = list[i].index * tiles->max_pages;
        for (int k = 0; k < num_pages(list[i].num); k++) {
            tiles->pages[count++] = (uint32_t)((first + k) * PAGE);
        }
    }
    if (count == 0) {
        return;
    }
    sg_bindings list_bind = *bind;
    list_bind.index_buffer = tiles->ibuf;
    list_bind.views[VIEW_TILE_LIST] =
        compute_list_write(&tiles->list, tiles->pages, (size_t)count * sizeof(uint32_t));
    list_bind.views[VIEW_TILE_ITEMS] = tiles->items_view;
    sg_apply_bindings(&list_bind);
    sg_draw(0, PAGE * tiles->desc.num_indices, count);
}
