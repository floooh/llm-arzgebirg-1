// LLM maintained
#include "clutter/clutter.h"

static struct {
    clutter_params_t params;
} state = {
    .params = { .range = 1.0f, .visible = true },
};

clutter_params_t* clutter_params(void) {
    return &state.params;
}

void clutter_set_quality(render_quality_t quality) {
    static const float density[RENDER_NUM_QUALITIES] = {
        [RENDER_QUALITY_LOW] = 0.0f, [RENDER_QUALITY_MEDIUM] = 1.0f, [RENDER_QUALITY_HIGH] = 1.6f,
    };
    state.params.density = density[quality];
}
