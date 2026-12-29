// LLM maintained
#pragma once
// Forests, single trees and ground plants. Trees are meshes close to the camera, then flat images ("impostors"), and
// in the far distance they are a part of the terrain.
#include "render/render.h"

// Can be changed at any time, the default values are in vegetation.c. All distances are in meters.
typedef struct {
    float lod_dist;         // from here on, trees have less detail
    float mesh_dist;        // from here on, trees are impostors, up to VEGETATION_MAX_MESH_DIST
    float density;          // share of the distant trees which are drawn
    float plant_range;      // for grass, up to VEGETATION_MAX_PLANT_RANGE
    bool trees, plants;     // false: hidden
} vegetation_params_t;
#define VEGETATION_MAX_MESH_DIST (130.0f)
#define VEGETATION_MAX_PLANT_RANGE (80.0f)
vegetation_params_t* vegetation_params(void);

// The atlas from procgen/foliage.h, the pixels can be freed after it.
void vegetation_set_foliage(const pixels_t* color, const pixels_t* normal);
// The leaves and the materials must be set before. Call with 0 to vegetation_num_steps()-1.
void vegetation_init(int step);
int vegetation_num_steps(void);
const char* vegetation_step_name(int step);
// The number of plants which are created in a frame is limited, unless 'all' is set. Returns what is still missing.
int vegetation_update(vec3_t eye, bool all);
void vegetation_draw(render_stage_t stage, int cascade);
int vegetation_num_trees(void);     // drawn as mesh
// 0: low, 1: medium, 2: high
void vegetation_set_quality(int quality);
// The next two are only for src/collision/. Moves a position out of the trunks.
void vegetation_push(vec3_t* pos, float radius);
// Distance to the closest tree, but not more than 'max'. In a crown, leaves can be closer, but trunks can't.
float vegetation_distance(vec3_t pos, float max);
