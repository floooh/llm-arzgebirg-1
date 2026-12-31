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

void culling_add(culling_group_t group, culling_result_t result, vec2_t center, float size) {
    // it's only for looking at it, so it doesn't matter if something is missing
    if (state.active && state.num < MAX_ITEMS) {
        state.items[state.num++] = (culling_item_t){ center, size, group, result };
    }
}

bool culling_is_visible(culling_group_t group, render_stage_t stage, vec3_t center, float radius, float size) {
    const bool visible = render_is_visible(center, radius);
    if (stage == RENDER_SCENE) {
        culling_add(group, visible ? CULLING_DRAWN : CULLING_OUTSIDE, vec2(center.x, center.z), size);
    }
    return visible;
}
