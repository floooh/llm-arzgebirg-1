// LLM maintained
#pragma once
// Draws the small things around the buildings, see procgen/detail.h. They are collected again in each frame, with less
// detail in the distance, so there's only one draw call for each type.
#include "render/objects.h"
#include "procgen/detail.h"

typedef struct {
    object_instance_t instance;
    float size;                     // in meters, for how long it can be seen
    float radius;                   // around its position
} detail_item_t;

// the details of one cell, sorted by type
typedef struct {
    detail_item_t* items;
    int first[NUM_DETAIL_TYPES + 1];
    vec3_t center;
    float radius;
} detail_group_t;

void details_init(void);
detail_group_t details_create_group(const detail_list_t* list, vec3_t center, float radius);
void details_destroy_group(detail_group_t* group);
// Call this for each frame: begin, add all groups which are close, end. The groups must stay valid until the end.
void details_begin(vec3_t eye);
void details_add(const detail_group_t* group);
void details_end(void);
// not for the wide shadow map
void details_draw(render_stage_t stage, int cascade);
