// LLM maintained
#pragma once
// Render passes, camera, light, and shared resources. The things which are drawn have their own modules.
#include "sokol_gfx.h"
#include "base/common.h"
#include "procgen/pixels.h"

#define SCENE_SAMPLES (4)
// The last shadow map is for everything which is far away. It has less detail, and is only drawn again after the camera
// or the sun have moved.
#define SHADOW_NUM (3)
#define SHADOW_WIDE (SHADOW_NUM - 1)
// direction of the wind, for plants and clouds
#define WIND_X (0.83f)
#define WIND_Y (0.55f)

typedef struct {
    vec3_t eye, right, up, fwd;
    float tan_x, tan_y;             // tan(fov/2)
    mat44_t view_proj;              // relative to the eye
    int width, height;              // of the scene in pixels
} view_t;

// Everything below the top is in the fog
typedef struct {
    float density;                  // per meter, 0: no fog
    float top, soft;                // height of the top, and how thick the part is where the fog gets thinner
    float above;                    // how much is above the eye, in meters of the densest fog
} fog_t;

// The light in the whole scene, from the sun or the moon, and the sky which is needed by all shaders. The subsystem sky
// creates it.
typedef struct {
    vec3_t dir;                     // to the sun, or to the moon at night
    vec3_t color;
    // Light from the sky and the ground on a surface with the normal n:
    // ambient[0] + n.x * ambient[1] + n.y * ambient[2] + n.z * ambient[3]
    vec3_t ambient[4];
    vec3_t air;                     // color of the air in the shadow
    float dusk;                     // 1 in the evening and at night
    float mist;                     // in the valleys
    fog_t fog;
    vec2_t sky_axis;                // horizontal direction to the sun, also at night
    sg_view sky_map;                // see sky_color() in common.glsl
    float cloud_cover;
    vec2_t cloud_movement;
    sg_view cloud_map;              // see cloud_shadow()
    vec4_t cloud_a, cloud_b;        // see fs_frame, for sky_with_clouds() in sky.glsl
} render_light_t;

typedef struct {
    vec3_t eye;
    float yaw, pitch;               // radians, yaw 0 looks north (-z), positive turns to the right
    float fov;                      // vertical, radians
    float clearance;                // no wall, trunk or ground is closer to the eye than this
    float ground;                   // height of the terrain below the eye
    render_light_t light;
    float weather;                  // 0: clear sky, 1: heavy clouds
    float time;                     // for animations, seconds
    float fade;                     // 1: black
    float adaptation;               // of the eye, factor for the exposure
} render_frame_t;

// Can be changed at any time, the default values are in render.c, only the scale is from render_init().
typedef struct {
    float scale;                    // resolution of the scene, up to 1
    float shadow_radius[SHADOW_NUM];
    // factors for the light and the air
    float ambient, haze, mist, rays, wind;
    float exposure;
    float white, contrast, saturation, tint;    // see fs_post in post.glsl
} render_params_t;

// for slow and fast devices
typedef enum {
    RENDER_QUALITY_LOW,
    RENDER_QUALITY_MEDIUM,
    RENDER_QUALITY_HIGH,
    RENDER_NUM_QUALITIES,
} render_quality_t;

typedef enum {
    RENDER_SHADOW,
    RENDER_SCENE,
    RENDER_BAKE,                    // impostors
    RENDER_GROUND,                  // how much light from the sky is hidden by trees, from above
    RENDER_SOIL,                    // color and height of the ground around the camera, from above
} render_stage_t;

// what the ground consists of, also in common.glsl
typedef enum {
    COVER_NONE,                     // nothing lies on it
    COVER_MEADOW,
    COVER_PASTURE,                  // short grass, also in gardens and beside roads
    COVER_WILD,
    COVER_FALLOW,
    COVER_VERGE,                    // high herbs beside a road, nobody mows or plows there
    COVER_CLEARED,                  // where the forest was cut
    COVER_YARD,
    COVER_FIELD,                    // between the stalks of grain
    COVER_STUBBLE,
    COVER_SOIL,
    COVER_NEEDLES,                  // forest floor below conifers
    COVER_LEAVES,                   // and below other trees
    COVER_MOSS,                     // here and there in all forests
    COVER_ROAD,
    COVER_SHORE,                    // also the bed of a stream
    COVER_SPOIL,                    // from a mine
    COVER_SCREE,                    // rock which isn't steep
    NUM_GROUND_COVERS,
} ground_cover_t;

typedef struct {
    render_quality_t quality;
    float scale;                    // see render_params_t
} render_init_t;

void render_init(const render_init_t* desc);
// resolution, and light in the air
void render_set_quality(render_quality_t quality);
render_params_t* render_params(void);
void render_begin_frame(const render_frame_t* frame);
const view_t* render_view(void);
// at night, this is the direction to the moon
vec3_t render_sun_dir(void);

// sphere in front of the camera (or inside of the current shadow map)
bool render_is_visible(vec3_t center, float radius);
// the same for one of the first shadow maps, can be used before its pass
bool render_is_in_shadow_map(int cascade, vec3_t center, float radius);
// False: this shadow map is still up to date, and there's no pass. Call it with 0 to SHADOW_NUM-1.
bool render_begin_shadow_pass(int cascade);
void render_end_shadow_pass(void);
// For the same area as the wide shadow map, and only drawn together with it. False: nothing to do
bool render_begin_ground_pass(void);
void render_end_ground_pass(void);
sg_view render_ground_map(void);
// Houses and trees use this map to hide their edge in the ground. False: it's still up to date. 'changed': the ground
// has got more detail since the last frame.
bool render_begin_soil_pass(bool changed);
void render_end_soil_pass(void);
// The same area: R: ground_cover_t, G: how much of it, B: size of the things on it, A: how wet it is
sg_view render_cover_map(void);
// 'vs_soil_area' in common.glsl, for shaders without vs_common
vec4_t render_soil_area(void);
void render_begin_scene_pass(void);
// Ends the scene pass, and copies the image to the screen. The new pass stays open. 'offscreen' is optional.
void render_begin_display_pass(const sg_pass* offscreen);
// draws nothing but a background color
void render_begin_loading_pass(void);

// for the shaders which include common.glsl
void render_bind(sg_bindings* bind);
void render_bind_materials(sg_bindings* bind);
void render_apply_uniforms(render_stage_t stage);
// only for full screen passes, their vertex shaders have no uniforms
void render_apply_fs_uniforms(void);
void render_set_sun_map(sg_view view);
// the pixels can be freed after it
void render_set_materials(const pixels_t* color, const pixels_t* normal);
// with the depth, color and MSAA settings of the pass
sg_pipeline render_make_pipeline(render_stage_t stage, const sg_pipeline_desc* desc);
// for pipelines which draw meshes from procgen/mesh.h, the buffer slot is always 0
#define RENDER_NO_ATTR (-1)     // for the normal or the texture coordinates, if the shader has none
void render_init_mesh_layout(sg_vertex_layout_state* layout, int attr_pos, int attr_normal, int attr_uv,
                             int attr_color);
