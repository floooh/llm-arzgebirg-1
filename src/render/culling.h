// LLM maintained
#pragma once
// Remembers what the CPU has left out of the picture and why, for the window "culling" of the debug UI. It's only about
// the picture itself, not about the shadow maps. Nothing is recorded while the window is closed, and the version
// without the UI only has the tests.
#include "render/horizon.h"
#include "render/render.h"

typedef enum {
    CULLING_TERRAIN,                // chunks
    CULLING_ROCKS,
    CULLING_TREES,                  // meshes
    CULLING_FOREST,                 // tiles with impostors
    CULLING_PLANTS,                 // tiles
    CULLING_BUILDINGS,              // squares with a few buildings
    CULLING_HOUSES,                 // single ones in the squares nearby
    CULLING_PROPS,                  // tiles
    CULLING_DETAILS,                // single ones in the squares and tiles in the picture
    CULLING_WATER,                  // parts of streams
    CULLING_NUM_GROUPS,
} culling_group_t;

typedef enum {
    CULLING_DRAWN,
    CULLING_OUTSIDE,                // of the picture
    CULLING_OBSCURED,               // by hills
    CULLING_NUM_RESULTS,
} culling_result_t;

// a rectangle on the ground
typedef struct {
    vec2_t lo, hi;
    culling_group_t group;
    culling_result_t result;
} culling_item_t;

#if defined(MIRIQUIDI_UI)
// Forgets everything. Until the next call, new items are only recorded if 'active' is set.
void culling_begin_frame(bool active);
int culling_num_items(void);
const culling_item_t* culling_item(int index);
void culling_add(culling_group_t group, culling_result_t result, vec2_t lo, vec2_t hi);
// Like render_is_visible(), and records the result if the stage is RENDER_SCENE. 'size' is only for the UI.
bool culling_is_visible(culling_group_t group, render_stage_t stage, vec3_t center, float radius, float size);
// Only for the picture itself, because something behind a hill can throw a shadow on it: the sphere must be in the
// picture, and the box not behind a hill. A sphere is much too high for hills if the thing is long and flat.
bool culling_is_box_visible(culling_group_t group, vec3_t center, float radius, vec3_t lo, vec3_t hi);
#else
static inline void culling_add(culling_group_t group, culling_result_t result, vec2_t lo, vec2_t hi) {
    (void)group; (void)result; (void)lo; (void)hi;
}
static inline bool culling_is_visible(culling_group_t group, render_stage_t stage, vec3_t center, float radius,
                                      float size) {
    (void)group; (void)stage; (void)size;
    return render_is_visible(center, radius);
}
static inline bool culling_is_box_visible(culling_group_t group, vec3_t center, float radius, vec3_t lo, vec3_t hi) {
    (void)group;
    return render_is_visible(center, radius) && !horizon_is_hidden(lo, hi);
}
#endif
