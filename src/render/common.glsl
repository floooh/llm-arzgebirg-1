// LLM maintained
// Shared code for all shaders: camera, light, shadows, air.
// NOTE: the slots used here are reserved in all these shaders: uniform blocks 0 and 1, views 0 to 4 and 13 to 15,
// samplers 0 to 3. With fs_soil or vs_soil also views 11 and 12, and sampler 6. With vs_block also uniform block 2.
// COMPUTE is set in the version with storage buffers, they have the views from 16 on.
@ctype mat4 mat44_t
@ctype vec4 vec4_t
@ctype vec3 vec3_t

@block crop_height
// How high the terrain is raised in fields of grain, from the ground to the top. Relative to the range of the plants.
#define CROP_LOW (0.55)
#define CROP_FULL (0.70)     // also in plants.c
// Closer than that, it's only raised by this part of the height. It hides the lower ends of the stalks, and everything
// behind them, so there's much less to draw.
#define CROP_FLOOR (0.42)
#define CROP_FLOOR_START (0.10)
#define CROP_FLOOR_END (0.28)
@end

@block vs_common
layout(binding=0) uniform vs_frame {
    mat4 view_proj;     // without the position of the camera, see to_clip(). In the shadow pass: view of the light
    vec4 vs_eye;        // w: time in seconds
    vec4 wind;          // xy: direction, z: strength
    vec4 vs_soil_area;  // the same as soil_area
};

@include_block crop_height

// The debug view draws the same geometry without any textures, see "Debug view" in docs/spec/rendering.md. Its shaders
// define DEBUG_VIEW and only have these two outputs, all others are normal variables: sokol-shdc doesn't allow outputs
// which the fragment shader doesn't use.
#ifdef DEBUG_VIEW
#define VARYING
out vec3 debug_pos;             // relative to the camera, otherwise the derivatives aren't precise enough
flat out vec3 debug_color;

// As a function, main() is inlined, and then nothing is left of the unused variables. Otherwise there are warnings.
void debug_vertex();
void main() {
    debug_vertex();
}
#define main debug_vertex

uint debug_hash(uint a) {
    uint h = a * 747796405u + 2891336453u;
    h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
    return (h >> 22u) ^ h;
}

vec3 debug_random(uint a) {
    uint h = debug_hash(a);
    return vec3(h & 255u, (h >> 8u) & 255u, (h >> 16u) & 255u) / 255.0;
}

// A similar color for all things of a kind, but each 'id' is a bit different, and each 'part' of it even less.
void debug_set_color(vec3 kind, uint id, uint part) {
    vec3 a = debug_random(id), b = debug_random(part);
    debug_color = mix(mix(kind, a, 0.35), b, 0.15) * (0.35 + 0.65 * a.x) * (0.6 + 0.7 * b.x);
}
#else
#define VARYING out
#endif

// From world to clip space. The camera is subtracted first: world coordinates are up to 5000 m, a matrix with the
// position of the camera would round the depth to a few centimeters.
vec4 to_clip(vec3 world_pos) {
#ifdef DEBUG_VIEW
    debug_pos = world_pos - vs_eye.xyz;
#if !COMPUTE
    // the shaders don't know what they draw
    debug_color = vec3(0.4);
#endif
#endif
    return view_proj * vec4(world_pos - vs_eye.xyz, 1.0);
}

// moves plants in the wind, 'weight' is 0 at the ground
vec3 wind_offset(vec3 world_pos, float weight) {
    float t = vs_eye.w;
    float gust = 0.5 + 0.5 * sin(dot(world_pos.xz, wind.xy) * 0.045 - t * 0.9);
    float sway = sin(t * 1.7 + world_pos.x * 0.35 + world_pos.z * 0.27) + 0.5 * sin(t * 3.1 + world_pos.x * 1.3);
    vec2 d = wind.xy * wind.z * (0.35 + gust) * (0.6 + 0.35 * sway);
    return vec3(d.x, -0.15 * abs(sway) * wind.z, d.y) * weight;
}
@end

// For things which must look like the ground they stand on. Needs vs_soil_area, it's in vs_common. These are the maps
// of fs_soil in the same slots, but sokol-shdc needs other names for them in a vertex shader.
@block vs_soil
@image_sample_type vs_soil_depth unfilterable_float
layout(binding=11) uniform texture2D vs_soil_color;
layout(binding=12) uniform texture2D vs_soil_depth;
@sampler_type vs_soil_smp nonfiltering
layout(binding=6) uniform sampler vs_soil_smp;

vec3 to_linear(vec3 srgb) {
    return pow(abs(srgb), vec3(2.2));
}

float soil_depth_at(ivec2 p) {
    return texelFetch(sampler2D(vs_soil_depth, vs_soil_smp), p, 0).x;
}

float soil_height_at(ivec2 p) {
    return vs_soil_area.y - 240.0 * soil_depth_at(p);
}

// Color and normal of the ground. They aren't changed where the map ends.
void ground_below(vec2 pos, inout vec3 color, inout vec3 n) {
    vec2 p = (pos - vs_soil_area.xz) / vs_soil_area.w;
    float known = 1.0 - smoothstep(0.75, 0.87, length(p));
    if (known > 0.0) {
        // SOIL_SIZE and 2 * SOIL_RANGE. Two pixels are 1 m
        const int size = 256;
        ivec2 i = ivec2((p * 0.5 + 0.5) * float(size));
        vec2 slope = vec2(soil_depth_at(i + ivec2(1, 0)) - soil_depth_at(i - ivec2(1, 0)),
            soil_depth_at(i + ivec2(0, 1)) - soil_depth_at(i - ivec2(0, 1))) * 240.0;
        float width = 4.0 * vs_soil_area.w / float(size);
        n = normalize(mix(n, normalize(vec3(slope.x, width, slope.y)), known));
        color = mix(color, to_linear(texelFetch(sampler2D(vs_soil_color, vs_soil_smp), i, 0).xyz), known);
    }
}
@end

// For shaders which are drawn with render/blocks.h. They get 'block' from here, with the params of block_draw_t.
@block vs_block
#if COMPUTE
struct block_item_t {
    vec4 params[2];
    uint first_vertex, pad0, pad1, pad2;
};
layout(binding=16) readonly buffer block_list_ssbo { block_item_t block_list[]; };
#define block (block_list[gl_InstanceIndex].params)

// in the storage buffer with the vertices, its binding is 17
uint block_vertex() {
#ifdef DEBUG_VIEW
    debug_set_color(vec3(1.0, 0.45, 0.05), block_list[gl_InstanceIndex].first_vertex, 0u);
#endif
    return block_list[gl_InstanceIndex].first_vertex + uint(gl_VertexIndex);
}
#else
layout(binding=2) uniform block_params {
    vec4 block[2];
};
#endif
@end

// For shaders which are drawn with render/tiles.h. load_item() sets the first three, and returns the number of the
// vertex in the shape.
@block vs_tile
#if COMPUTE
struct tile_page_t { uint first_item; };
struct tile_item_t {
    float x, y, z;
    uint data, look;
};
layout(binding=16) readonly buffer tile_list_ssbo { tile_page_t tile_list[]; };
layout(binding=17) readonly buffer tile_items_ssbo { tile_item_t tile_items[]; };
vec3 inst_pos;
uvec4 inst_data;
vec4 inst_look;
int load_item(int shape_verts) {
    tile_item_t item = tile_items[tile_list[gl_InstanceIndex].first_item + uint(gl_VertexIndex / shape_verts)];
    inst_pos = vec3(item.x, item.y, item.z);
    inst_data = uvec4(item.data & 255u, (item.data >> 8u) & 255u, (item.data >> 16u) & 255u, item.data >> 24u);
    inst_look = unpackUnorm4x8(item.look);
#ifdef DEBUG_VIEW
    debug_set_color(vec3(0.1, 0.9, 0.1), tile_list[gl_InstanceIndex].first_item, 0u);
#endif
    return gl_VertexIndex % shape_verts;
}
#else
layout(location=0) in vec3 inst_pos;
layout(location=1) in uvec4 inst_data;
layout(location=2) in vec4 inst_look;
int load_item(int shape_verts) {
    return gl_VertexIndex;
}
#endif
@end

// For shaders which are drawn with render/meshes.h
@block vs_meshes
#if COMPUTE
struct mesh_piece_t { uint first_index, num_indices, first_vertex, instance; };
struct mesh_index_t { uint i; };
layout(binding=16) readonly buffer mesh_list_ssbo { mesh_piece_t mesh_list[]; };
layout(binding=18) readonly buffer mesh_indices_ssbo { mesh_index_t mesh_indices[]; };

// in the storage buffer with the vertices, its binding is 17
uint mesh_vertex() {
    mesh_piece_t piece = mesh_list[gl_InstanceIndex];
#ifdef DEBUG_VIEW
    debug_set_color(vec3(0.1, 0.35, 1.0), piece.first_vertex, piece.first_index);
#endif
    // the triangles after the end of the piece have no area
    uint k = min(uint(gl_VertexIndex), piece.num_indices - 1u);
    return piece.first_vertex + mesh_indices[piece.first_index + k].i;
}

#ifdef DEBUG_VIEW
// Another color for each copy of a mesh. The number of an instance can change in each frame, its position doesn't.
void debug_copy(float x, float z) {
    mesh_piece_t piece = mesh_list[gl_InstanceIndex];
    debug_set_color(vec3(0.1, 0.35, 1.0), floatBitsToUint(x) ^ debug_hash(floatBitsToUint(z)), piece.first_index);
}
#endif

// in the storage buffer with the instances, its binding is 19
uint mesh_instance() {
    return mesh_list[gl_InstanceIndex].instance;
}
#endif
@end

// For meshes from procgen/mesh.h which are drawn with render/meshes.h: vertex_t, load_vertex() must be called first.
// WebGL2 has a warning for each attribute which is declared but not used, that's what ONLY_POS and NO_NORMAL are for.
@block vs_object
@include_block vs_meshes
#if COMPUTE
struct object_vertex_t {
    float x, y, z;
    uint normal;
    float u, v;
    uint color;
};
layout(binding=17) readonly buffer object_verts_ssbo { object_vertex_t object_verts[]; };
vec3 pos;
vec4 normal, color0;
vec2 texcoord;
void load_vertex() {
    object_vertex_t v = object_verts[mesh_vertex()];
    pos = vec3(v.x, v.y, v.z);
    normal = unpackSnorm4x8(v.normal);
    texcoord = vec2(v.u, v.v);
    color0 = unpackUnorm4x8(v.color);
}
#else
layout(location=0) in vec3 pos;
#ifndef ONLY_POS
#ifndef NO_NORMAL
layout(location=1) in vec4 normal;
#endif
layout(location=2) in vec2 texcoord;
layout(location=3) in vec4 color0;
#endif
void load_vertex() { }
#endif
@end

// The scene is stored in a texture with 10 bits per channel. Bright light has no limit, and the curve is similar to
// the one of the eye, so that filters and antialiasing also work with these values.
@block hdr
vec3 hdr_encode(vec3 c) {
    c = max(c, 0.0);
    return sqrt(c / (1.0 + c));
}

vec3 hdr_decode(vec3 c) {
    c = min(c * c, 0.996);
    return c / (1.0 - c);
}
@end

@block cloud_common
const float CLOUD_PERIOD = 16.0;        // of the cloud map
const float CLOUD_SCALE = 0.0006;       // from meters to the cloud map
const float CLOUD_BASE = 1500.0;        // height of the clouds, from the lowest point of the world
const float CLOUD_TOP = 2350.0;
const float EARTH_RADIUS = 6371000.0;

// The cloud map is used twice: the second one is much larger, for groups of clouds and gaps between them.
float cloud_thick(float cells, float groups) {
    return cells + (groups - 0.47) * 0.75;
}
const float CLOUD_GROUPS = 0.17;

// 'thick' is from cloud_thick(), 'amount' is the weather
float cloud_cover(float thick, float amount) {
    return smoothstep(0.77 - 0.42 * amount, 0.90 - 0.42 * amount, thick);
}
@end

@block value_noise
float hash21(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i), b = hash21(i + vec2(1, 0)), c = hash21(i + vec2(0, 1)), d = hash21(i + vec2(1, 1));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
@end

@block fs_common
@include_block value_noise
@include_block hdr
@include_block cloud_common
layout(binding=1) uniform fs_frame {
    mat4 shadow_near;   // world space to texture coordinates
    mat4 shadow_far;
    mat4 shadow_wide;
    vec4 wide_center;   // of the wide shadow map, w: radius
    vec4 eye;           // w: time in seconds
    vec4 sun_dir;       // xyz: direction to the sun, w: size of a shadow map texel (near)
    vec4 sun_color;     // w: exposure
    vec4 ambient;       // see render_light_t, w: 1 in the evening and at night
    vec4 ambient_x;     // w: size of a shadow map texel (far)
    vec4 ambient_y;     // w: brightness of the ambient light
    vec4 ambient_z;     // w: how much the haze in front of the land glows
    vec4 sky_axis;      // xy: horizontal direction to the sun
    vec4 air;           // color of the air in the shadow
    vec4 air_grid;      // xy: size of a slice in pixels, z: number of slices, w: their number of rows
    vec4 screen;        // xy: size of a pixel, z: 1 for soft shadows, 0 for cheaper ones, w: size of a pixel of the
                        // wide shadow map
    // the two pictures of the sky, see sky/impl/clouds.h
    vec4 cloud_a;       // xyz: from the eye in the picture to the eye now, w: how much of the second picture
    vec4 cloud_b;
    vec4 haze;          // x: density, y: 1 / height falloff, z: density of the mist in the valleys, w: its height
    vec4 fog;           // x: density, y: height of its top, z: 1 / thickness of the soft part, w: fog_above() the eye
    vec4 rays;          // x: density of the dust and mist which makes rays of light visible, y: their strength
    vec4 shadow_range;  // x: distance where the far shadow map ends, y: cloud cover, zw: cloud movement
    vec4 soil_area;     // xz: center of the maps in fs_soil, y: height where the depth is 0, w: radius
};
layout(binding=0) uniform texture2D shadow_map;
layout(binding=0) uniform sampler shadow_smp;
layout(binding=13) uniform texture2D shadow_wide_map;
// far away shadows, R: only mountains, G: with trees
layout(binding=1) uniform texture2D sun_map;
layout(binding=1) uniform sampler clamp_smp;
// how thick the clouds are, see sky/impl/clouds.glsl
layout(binding=2) uniform texture2D cloud_map;
layout(binding=2) uniform sampler cloud_smp;

// see sky/impl/atmosphere.h
layout(binding=14) uniform texture2D sky_map;

// see air_light()
layout(binding=15) uniform texture2D air_map;

const float world_size = 10240.0;
const float SOIL_SIZE = 256.0;      // the same as in render.c
const float SOIL_RANGE = 120.0;
const float AIR_COLUMNS = 8.0;

vec3 to_lin(vec3 srgb) {
    return pow(abs(srgb), vec3(2.2));
}

vec3 sky_color(vec3 d) {
    float side = dot(d.xz, sky_axis.xy) / max(length(d.xz), 0.0001);
    vec2 uv = vec2(sqrt(sqrt(max(0.5 - 0.5 * side, 0.0))), sqrt(max(d.y, 0.0)));
    return textureLod(sampler2D(sky_map, clamp_smp), uv, 0.0).xyz;
}

// Each sample has another depth, up to 'soft' closer to the light: the shadow only gets completely dark at this
// distance behind the thing which throws it.
float sample_shadow(vec3 p, float bias, float radius, float soft) {
    float sum = 0.0;
    if (screen.z < 0.5) {
        for (int i = 0; i < 4; i++) {
            vec2 d = vec2(float(i & 1), float(i >> 1)) * 1.4 - 0.7;
            vec2 uv = p.xy + d * radius * vec2(0.5, 1.0);
            float z = p.z - bias - soft * (float(i) + 0.5) / 4.0;
            sum += textureLod(sampler2DShadow(shadow_map, shadow_smp), vec3(uv, z), 0.0);
        }
        return 0.25 * sum;
    }
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 uv = p.xy + vec2(float(x), float(y)) * radius * vec2(0.5, 1.0);
            // 0 to 8 in mixed order, otherwise one side of the filter would be closer to the light
            float k = mod(float(y * 3 + x + 4) * 4.0, 9.0);
            sum += texture(sampler2DShadow(shadow_map, shadow_smp), vec3(uv, p.z - bias - soft * (k + 0.5) / 9.0));
        }
    }
    return sum / 9.0;
}

// How many meters of the densest fog are above this height. The top of the fog is soft.
float fog_above(float height) {
    float x = (fog.y - height) * fog.z;
    return (x > 12.0 ? x : log(1.0 + exp(x))) / fog.z;
}

// Most of the light in the fog only changes its direction a bit, so more of it arrives than one can see through.
float fog_shadow(float height) {
    return fog.x > 0.0 ? exp(-0.35 * fog.x * fog_above(height) / max(sun_dir.y, 0.2)) : 1.0;
}

float cloud_shadow(vec3 wp) {
    vec2 p = wp.xz + sun_dir.xz / max(sun_dir.y, 0.15) * (CLOUD_BASE + 150.0 - wp.y);
    vec2 uv = (p * CLOUD_SCALE + shadow_range.zw) / CLOUD_PERIOD;
    float thick = cloud_thick(texture(sampler2D(cloud_map, cloud_smp), uv).x,
                              texture(sampler2D(cloud_map, cloud_smp), uv * CLOUD_GROUPS).x);
    return 1.0 - (0.62 + 0.24 * shadow_range.y) * cloud_cover(thick, shadow_range.y);
}

// Shadows of the mountains. x: without forests, y: with them, z: height of the shadow with them. The texture has two
// maps: the world is at the top, and below are the surroundings with a lower resolution, see sunmap.c.
vec3 mountain_shadow(vec2 p) {
    vec2 uv = p / world_size + 0.5;
    // half a pixel less, so that the filter doesn't read the other map
    vec2 inner = clamp(uv, 0.5 / 1024.0, 1.0 - 0.5 / 1024.0) * vec2(1.0, 2.0 / 3.0);
    vec2 outer = clamp(p / (5.0 * world_size) + 0.5, 0.5 / 512.0, 1.0 - 0.5 / 512.0) / vec2(2.0, 3.0)
        + vec2(0.0, 2.0 / 3.0);
    bool outside = any(greaterThan(abs(uv - 0.5), vec2(0.5)));
    return textureLod(sampler2D(sun_map, clamp_smp), outside ? outer : inner, 0.0).xyz;
}

float air_shadow_height(vec2 p) {
    return mountain_shadow(p).z * 1020.0;
}

// Trees and houses which are too far away for the other shadow maps. x: 0 in the shadow, y: 1 where the map ends
vec2 wide_shadow(vec3 wp, vec3 n) {
    float end = smoothstep(wide_center.w * 0.75, wide_center.w * 0.93, distance(wp.xz, wide_center.xz));
    vec3 p = (shadow_wide * vec4(wp + n * 1229.0 * screen.w, 1.0)).xyz;
    vec2 e = abs(p.xy * 2.0 - 1.0);
    end = max(end, smoothstep(0.94, 0.99, max(e.x, e.y)));
    if (end >= 1.0) {
        return vec2(1.0);
    }
    // two pixels are enough, each one is already filtered
    vec2 d = vec2(0.6, 0.4) * screen.w;
    float a = textureLod(sampler2DShadow(shadow_wide_map, shadow_smp), vec3(p.xy + d, p.z), 0.0);
    float b = textureLod(sampler2DShadow(shadow_wide_map, shadow_smp), vec3(p.xy - d, p.z), 0.0);
    return vec2(0.5 * (a + b), end);
}

// 0: dark, 1: in the sun. soft: distance in meters until a shadow is completely dark, only for the first shadow map
float soft_sun_shadow(vec3 wp, vec3 n, float soft) {
    float dist = distance(wp, eye.xyz);
    vec3 baked = mountain_shadow(wp.xz);
    float res = cloud_shadow(wp) * fog_shadow(wp.y);
    float fade = smoothstep(shadow_range.x * 0.75, shadow_range.x, dist);
    float far = 1.0;
    if (fade > 0.0) {
        vec2 wide = wide_shadow(wp, n);
        far = mix(wide.x * baked.x, baked.y, wide.y);
        if (fade >= 1.0) {
            return res * far;
        }
    }
    // moved by about 1.5 pixels of the shadow map, otherwise a surface would be in its own shadow
    vec3 p = (shadow_near * vec4(wp + n * 74.5 * sun_dir.w, 1.0)).xyz;
    vec2 e = abs(p.xy * 2.0 - 1.0);
    // trees cast different shadows in both maps, a border would be visible in their crowns
    float to_far = smoothstep(0.80, 0.96, max(e.x, e.y)), s = 1.0;
    if (to_far < 1.0) {
        float depth_per_meter = length(vec3(shadow_near[0].z, shadow_near[1].z, shadow_near[2].z));
        s = sample_shadow(vec3(p.x * 0.5, p.yz), 0.0004, sun_dir.w, soft * depth_per_meter);
    }
    if (to_far > 0.0) {
        p = (shadow_far * vec4(wp + n * 273.0 * ambient_x.w, 1.0)).xyz;
        e = abs(p.xy * 2.0 - 1.0);
        bool inside = max(e.x, e.y) < 0.98;
        s = mix(s, inside ? sample_shadow(vec3(p.x * 0.5 + 0.5, p.yz), 0.0006, ambient_x.w, 0.0) : 1.0, to_far);
    }
    return res * mix(s * baked.x, far, fade);
}

float sun_shadow(vec3 wp, vec3 n) {
    return soft_sun_shadow(wp, n, 0.0);
}

// How much light of the sun a meadow gets, in 'soft' is the share of the grass. Its blades also catch a low sun.
float ground_light(vec3 n, float soft) {
    float w = 0.07 * soft;
    return max(dot(n, sun_dir.xyz) * (1.0 - w) + w, 0.0);
}

vec3 ambient_light(vec3 n) {
    vec3 c = ambient.xyz + ambient_x.xyz * n.x + ambient_y.xyz * n.y + ambient_z.xyz * n.z;
    return max(c, 0.0) * ambient_y.w;
}

// distance of the slices, t: 0 to 1
float air_distance(float t) {
    return 8.0 * (exp(t * 8.1) - 1.0);
}

// The air between the eye and this pixel, see air.glsl. x: how much of it is in the sun, y: light of the rays
vec2 air_light(float dist) {
    vec2 uv = clamp(gl_FragCoord.xy * screen.xy, 0.5 / air_grid.xy, 1.0 - 0.5 / air_grid.xy);
    // each slice contains the sum at its end
    float t = clamp(log(dist / 8.0 + 1.0) / 8.1 * air_grid.z - 1.0, 0.0, air_grid.z - 1.001);
    float i = floor(t), j = i + 1.0;
    vec2 scale = 1.0 / vec2(AIR_COLUMNS, air_grid.w);
    vec2 a = (vec2(mod(i, AIR_COLUMNS), floor(i / AIR_COLUMNS)) + uv) * scale;
    vec2 b = (vec2(mod(j, AIR_COLUMNS), floor(j / AIR_COLUMNS)) + uv) * scale;
    return mix(textureLod(sampler2D(air_map, clamp_smp), a, 0.0).xy,
               textureLod(sampler2D(air_map, clamp_smp), b, 0.0).xy, t - i);
}

// Drops of water scatter most light straight ahead, so fog and rays are bright in the direction of the sun. 'c': cosine
// of the angle to the sun, the average of all directions is 1.
float forward_scatter(float c) {
    float k = 1.36 - 1.2 * c;
    return 0.64 / (k * sqrt(k));
}

// how much fog is between the eye and a point at this height
float fog_depth(float height, float dist) {
    if (fog.x <= 0.0) {
        return 0.0;
    }
    float up = height - eye.y;
    float part = abs(up) > 0.5 ? (fog.w - fog_above(height)) / up : 1.0 - exp(-fog.w * fog.z);
    return fog.x * dist * part;
}

// 'light': how much of it is in the sun
vec3 fog_color(vec3 d, float light) {
    vec3 grey = mix(air.xyz, vec3(dot(air.xyz, vec3(0.25, 0.65, 0.10))), 0.7);
    return grey * 1.25 + sun_color.xyz * light * (0.10 + 0.05 * forward_scatter(dot(d, sun_dir.xyz)));
}

vec3 ray_color(vec3 d, float light) {
    return sun_color.xyz * light * rays.y * ambient_z.w * forward_scatter(dot(d, sun_dir.xyz));
}

// aerial perspective: the air scatters more of the blue light
vec3 apply_air(vec3 c, vec3 wp) {
    vec3 v = wp - eye.xyz;
    float dist = length(v);
    vec3 d = v / max(dist, 0.001);
    float k = v.y * haze.y;
    float od = haze.x * dist * exp(-eye.y * haze.y) * (abs(k) > 0.001 ? (1.0 - exp(-k)) / k : 1.0);
    float od_fog = fog_depth(wp.y, dist);
    vec2 light = air_light(dist);
    vec3 t = exp(-od * vec3(0.62, 0.85, 1.25) - od_fog);
    vec3 lit = sky_color(normalize(vec3(d.x, max(d.y, 0.0) * 0.6 + 0.015, d.z)));
    vec3 color = mix(air.xyz, lit, light.x * ambient_z.w);
    if (od_fog > 0.0) {
        color = mix(color, fog_color(d, light.x), od_fog / (od + od_fog));
    }
    c = c * t + color * (1.0 - t);
    float mist = haze.z * (1.0 - exp(-dist * 0.0012)) * smoothstep(haze.w, haze.w * 0.25, wp.y);
    return mix(c, color * 1.05, mist) + ray_color(d, light.y);
}

// The same for the sky, its color already contains the haze.
vec3 apply_sky_air(vec3 c, vec3 d) {
    const float far = 30000.0;
    vec2 light = air_light(far);
    float od = fog_depth(eye.y + d.y * far, far);
    if (od > 0.0) {
        c = mix(fog_color(d, light.x), c, exp(-od));
    }
    return c + ray_color(d, light.y);
}

// all colors of the scene end here
vec4 finish(vec3 c, vec3 wp) {
    return vec4(hdr_encode(apply_air(c, wp) * sun_color.w), 1.0);
}
@end

// the fragment shader of the debug view, for all shaders with DEBUG_VIEW
@block fs_debug_view
in vec3 debug_pos;
flat in vec3 debug_color;
out vec4 frag_color;
void main() {
    vec3 n = normalize(cross(dFdx(debug_pos), dFdy(debug_pos)));
    float light = 0.45 + 0.55 * abs(dot(n, normalize(vec3(0.45, 0.80, 0.30))));
    // less haze than in the normal view, so that one still sees what is far away
    float haze_share = 0.6 * (1.0 - exp(-length(debug_pos) / 2500.0));
    frag_color = vec4(hdr_encode(mix(debug_color * light, vec3(0.6), haze_share)), 1.0);
}
@end

// Hides the hard edge where houses and trees stand in the ground. The maps show the ground around the camera from
// above.
@block fs_soil
@image_sample_type soil_depth unfilterable_float
layout(binding=11) uniform texture2D soil_color;            // W: ambient occlusion
layout(binding=12) uniform texture2D soil_depth;
@sampler_type soil_smp nonfiltering
layout(binding=6) uniform sampler soil_smp;

float soil_height(ivec2 p) {
    return soil_area.y - 2.0 * SOIL_RANGE * texelFetch(sampler2D(soil_depth, soil_smp), p, 0).x;
}

// Mixes the color and the normal with the ones of the ground, if it's only a few centimeters below.
void blend_soil(vec3 wp, inout vec3 color, inout vec3 n, inout float ao) {
    vec2 p = (wp.xz - soil_area.xz) / soil_area.w;
    float end = 1.0 - smoothstep(0.70, 0.85, length(p));
    if (end <= 0.0) {
        return;
    }
    vec2 uv = p * 0.5 + 0.5, texel = uv * SOIL_SIZE - 0.5, f = fract(texel);
    ivec2 i = ivec2(texel);
    float a = soil_height(i);
    // nearly all pixels end here, the slope between two texels isn't higher than this
    if (wp.y - a > 1.6) {
        return;
    }
    float b = soil_height(i + ivec2(1, 0)), c = soil_height(i + ivec2(0, 1)), d = soil_height(i + ivec2(1, 1));
    float h = wp.y - mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
    // splashes of mud and small plants reach higher in some places
    float side = (wp.x + wp.z) * 0.7;
    float top = 0.04 + 0.13 * vnoise(vec2(side, wp.x - wp.z) * 2.3);
    top += 0.17 * pow(vnoise(vec2(side * 9.0, wp.y * 6.0)), 2.0);
    float k = end * (1.0 - smoothstep(0.15 * top, top, h));
    if (k <= 0.0) {
        return;
    }
    vec4 soil = textureLod(sampler2D(soil_color, clamp_smp), uv, 0.0);
    float step_size = 2.0 * soil_area.w / SOIL_SIZE;
    vec3 up = normalize(vec3(a + c - b - d, 2.0 * step_size, a + b - c - d));
    color = mix(color, to_lin(soil.xyz), k);
    n = normalize(mix(n, up, k));
    ao = mix(ao, soil.w, k);
}
@end

@block fs_materials
layout(binding=3) uniform texture2DArray material_color;    // A: height
layout(binding=4) uniform texture2DArray material_normal;   // XY: normal, Z: ambient occlusion, W: roughness
layout(binding=3) uniform sampler repeat_smp;
@end
