// LLM maintained
#pragma once
// for both implementations of render/meshes.h
#include <assert.h>
#include "render/meshes.h"

// The next item of a list, together with the ones after it when they are the next indices of the same mesh.
static inline mesh_draw_t meshes_next(const mesh_draw_t* list, int num, int* pos) {
    mesh_draw_t res = list[(*pos)++];
    // otherwise an empty part would draw everything
    assert(res.num > 0 || res.first == 0);
    while (*pos < num && res.num > 0 && res.num_instances == 0) {
        const mesh_draw_t* next = &list[*pos];
        if (next->index != res.index || next->num == 0 || next->first != res.first + res.num) {
            break;
        }
        res.num += next->num;
        (*pos)++;
    }
    return res;
}
