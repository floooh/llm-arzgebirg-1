// LLM maintained
// only for the version with the debug UI
#include "render/culling.h"

#define MAX_ITEMS (16 * 1024)

static struct {
    culling_item_t items[MAX_ITEMS];
    int num;
    bool active;
} state;

void culling_begin_frame(bool active) {
    state.num = 0;
    state.active = active;
}

int culling_num_items(void) {
    return state.num;
}

const culling_item_t* culling_item(int index) {
    return &state.items[index];
}

void culling_add(culling_group_t group, culling_result_t result, vec2_t lo, vec2_t hi) {
    // it's only for looking at it, so it doesn't matter if something is missing
    if (state.active && state.num < MAX_ITEMS) {
        state.items[state.num++] = (culling_item_t){ lo, hi, group, result };
    }
}

bool culling_is_visible(culling_group_t group, render_stage_t stage, vec3_t center, float radius, float size) {
    const bool visible = render_is_visible(center, radius);
    if (stage == RENDER_SCENE) {
        const vec2_t lo = vec2(center.x - 0.5f * size, center.z - 0.5f * size);
        culling_add(group, visible ? CULLING_DRAWN : CULLING_OUTSIDE, lo, vec2(lo.x + size, lo.y + size));
    }
    return visible;
}

bool culling_is_box_visible(culling_group_t group, vec3_t center, float radius, vec3_t lo, vec3_t hi) {
    const culling_result_t result = !render_is_visible(center, radius) ? CULLING_OUTSIDE
        : (horizon_is_hidden(lo, hi) ? CULLING_OBSCURED : CULLING_DRAWN);
    culling_add(group, result, vec2(lo.x, lo.z), vec2(hi.x, hi.z));
    return result == CULLING_DRAWN;
}
