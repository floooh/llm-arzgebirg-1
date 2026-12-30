// LLM maintained
// Small things on the ground, only for the version with compute shaders. The first shader chooses what is visible in
// this frame, so nothing has to be stored for all the others.
@include ../../render/common.glsl

@block clutter_args
// sg_draw_indirect_args, and two counters
struct clutter_args {
    uint num_elements, num_instances, base_element, base_instance;
    uint num_items, num_pieces, pad0, pad1;
};
const uint MAX_ITEMS = 32768u;      // these are also in clutter_compute.c
const uint MAX_PIECES = 65536u;
const uint PIECE_INDICES = 48u;
@end

@cs cs_clutter_place
layout(local_size_x=8, local_size_y=8) in;
// sokol-shdc doesn't allow the block from vs_common in a compute shader
layout(binding=0) uniform place_params {
    mat4 view_proj;         // without the position of the camera
    vec4 place_eye;
    vec4 vs_soil_area;
    vec4 grid;              // x: density, y: factor for all distances, z: the longest range, w: half of the grid
    vec4 lod;               // x: size of a pixel in 1 m distance
};
@include_block vs_soil
@include_block clutter_args
layout(binding=5) uniform texture2D cover_map;

// for the comments see clutter_compute.c
struct clutter_type_info {
    float half_dist, range, widen, ground, follow, is_leaf, is_grass, stand;
};
struct clutter_rule {
    uint type_index;
    float end;              // sum of the numbers up to this rule
    float lo, hi, patchy, wide;
    float half_dist, range; // the longest ones of all rules for this kind of ground, only in the first rule
};
struct clutter_mesh {
    uint first_index, num_indices;
    float height, pad0;
};
struct clutter_item_out {
    float x, y, z;
    uint size, color, normal, axis, look;
};
struct clutter_piece_out {
    uint first_index, num_indices, first_vertex, item;
};
layout(binding=16) readonly buffer types_ssbo { clutter_type_info types[]; };
layout(binding=17) readonly buffer rules_ssbo { clutter_rule rules[]; };
layout(binding=18) readonly buffer meshes_ssbo { clutter_mesh meshes[]; };
layout(binding=19) writeonly buffer items_out_ssbo { clutter_item_out items_out[]; };
layout(binding=20) writeonly buffer pieces_out_ssbo { clutter_piece_out pieces_out[]; };
layout(binding=21) buffer args_ssbo { clutter_args args[]; };

// these are also in clutter_compute.c
const float TILE = 0.5;
const float CANDIDATES = 52.0;      // places per square meter
const int MAX_RULES = 6;
const float MAX_SIZE = 4.0;
// and these in procgen/clutter.h
const uint NUM_VARIANTS = 4u;
const uint NUM_LODS = 3u;

uint hash(uint a) {
    uint h = a * 747796405u + 2891336453u;
    h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
    return (h >> 22u) ^ h;
}

uint hash2(ivec2 p) {
    return hash(uint(p.x) + hash(uint(p.y)));
}

// the lowest 16 bits as a number from 0 to 1
float unit(uint h) {
    return float(h & 0xffffu) / 65535.0;
}

float noise(vec2 p) {
    ivec2 i = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = unit(hash2(i)), b = unit(hash2(i + ivec2(1, 0)));
    float c = unit(hash2(i + ivec2(0, 1))), d = unit(hash2(i + ivec2(1, 1)));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// in pixels of the soil map
vec2 soil_pos(vec2 p) {
    return ((p - vs_soil_area.xz) / vs_soil_area.w * 0.5 + 0.5) * 1024.0;
}

// between the pixels, otherwise small things would be above or below the ground
float ground_height(vec2 p) {
    vec2 t = soil_pos(p) - 0.5, f = fract(t);
    ivec2 i = ivec2(floor(t));
    float a = soil_height_at(i), b = soil_height_at(i + ivec2(1, 0));
    float c = soil_height_at(i + ivec2(0, 1)), d = soil_height_at(i + ivec2(1, 1));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// a sphere, but only for the sides of the picture
bool is_visible(vec3 p, float r) {
    vec4 c = view_proj * vec4(p - place_eye.xyz, 1.0);
    float sx = length(vec3(view_proj[0][0], view_proj[1][0], view_proj[2][0]));
    float sy = length(vec3(view_proj[0][1], view_proj[1][1], view_proj[2][1]));
    return c.w > -r && abs(c.x) < c.w + r * sqrt(1.0 + sx * sx) && abs(c.y) < c.w + r * sqrt(1.0 + sy * sy);
}

// which share of the things is left in a distance
float share_at(float dist, float half_dist) {
    float d = dist / half_dist;
    return 1.0 / (1.0 + d * d);
}

void add_item(vec3 pos, float size, float width, uint turn, float variation, float wet, clutter_type_info t,
              uint mesh) {
    uint item = atomicAdd(args[0].num_items, 1u);
    if (item >= MAX_ITEMS) {
        return;
    }
    vec3 color = vec3(0.1), n = vec3(0.0, 1.0, 0.0);
    ground_below(pos.xz, color, n);
    float ao = texelFetch(sampler2D(vs_soil_color, vs_soil_smp), ivec2(soil_pos(pos.xz)), 0).w;
    vec3 axis = normalize(mix(vec3(0.0, 1.0, 0.0), n, t.follow));
    clutter_mesh m = meshes[mesh];
    items_out[item].x = pos.x;
    items_out[item].y = pos.y;
    items_out[item].z = pos.z;
    items_out[item].size = packUnorm2x16(vec2(width, size) / MAX_SIZE);
    items_out[item].color = packUnorm4x8(vec4(sqrt(color), variation));
    items_out[item].normal = packUnorm4x8(vec4(n * 0.5 + 0.5, ao));
    items_out[item].axis = packUnorm4x8(vec4(axis * 0.5 + 0.5, m.height));
    items_out[item].look = packUnorm4x8(vec4(float(turn & 255u) / 256.0, t.ground, t.is_leaf, wet));
    uint num = (m.num_indices + PIECE_INDICES - 1u) / PIECE_INDICES;
    uint first = atomicAdd(args[0].num_pieces, num);
    for (uint i = 0u; i < num && first + i < MAX_PIECES; i++) {
        uint k = i * PIECE_INDICES;
        pieces_out[first + i].first_index = m.first_index + k;
        pieces_out[first + i].num_indices = min(m.num_indices - k, PIECE_INDICES);
        pieces_out[first + i].first_vertex = 0u;
        pieces_out[first + i].item = item;
    }
}

// Lowest and highest size, and width. The average of the places around it, so that there's no step in the grass where
// one kind of ground ends. Only for grass, which is the first rule of most kinds.
vec3 rule_size(vec2 p, clutter_rule rule) {
    vec3 own = vec3(rule.lo, rule.hi, rule.wide), sum = own;
    for (int i = 0; i < 4; i++) {
        vec2 dir = vec2(float(i & 1), float(i >> 1)) * 2.0 - 1.0;
        vec4 cover = texelFetch(sampler2D(cover_map, vs_soil_smp), ivec2(soil_pos(p + 1.1 * dir)), 0);
        clutter_rule other = rules[int(cover.x * 255.0 + 0.5) * MAX_RULES];
        bool same = other.type_index == rule.type_index && other.end > 0.0;
        sum += same ? vec3(other.lo, other.hi, other.wide) : own;
    }
    return sum / 5.0;
}

// 'rank' is 0 to 1, things with a high one are only there close to the camera
void place(vec2 p, uint h, float rank) {
    vec4 cover = texelFetch(sampler2D(cover_map, vs_soil_smp), ivec2(soil_pos(p)), 0);
    if (cover.y < 0.02 + 0.96 * unit(h)) {
        return;
    }
    h = hash(h);
    float number = unit(h) * CANDIDATES;
    int first = int(cover.x * 255.0 + 0.5) * MAX_RULES, k = 0;
    while (k < MAX_RULES && number >= rules[first + k].end) {
        k++;
    }
    if (k == MAX_RULES) {
        return;
    }
    clutter_rule rule = rules[first + k];
    clutter_type_info t = types[rule.type_index];
    h = hash(h);
    // large stands have some space between them, and get thinner at the edge
    vec2 at = p * (t.stand > 0.0 ? 1.0 / t.stand : 0.55) + 17.3 * float(rule.type_index);
    float places = t.stand > 0.0 ? smoothstep(0.44, 0.74, noise(at)) : smoothstep(0.42, 0.62, noise(at));
    if (unit(h) > mix(1.0, places, rule.patchy)) {
        return;
    }
    vec3 pos = vec3(p.x, ground_height(p), p.y);
    float dist = distance(pos, place_eye.xyz), share = share_at(dist, t.half_dist * grid.y);
    float fade = clamp((share - rank) / (0.3 * share + 0.01), 0.0, 1.0);
    // high herbs are visible from far away, it would be obvious that they grow
    bool is_high = t.stand > 0.0;
    float end = dist / (t.range * grid.y);
    fade *= 1.0 - smoothstep(is_high ? 0.85 : 0.65, 1.0, end);
    // large ones are close to each other, for instance in the tufts of grass
    float group = 0.65 * noise(p * 0.9) + 0.35 * noise(p * 2.6 + 40.0);
    h = hash(h);
    vec3 sizes = t.is_grass > 0.5 ? rule_size(p, rule) : vec3(rule.lo, rule.hi, rule.wide);
    float size = mix(sizes.x, sizes.y, clamp(0.5 * unit(h) * unit(h) + 1.5 * group - 0.5, 0.0, 1.0));
    size *= mix(1.0, 0.3 + 0.7 * cover.z, t.is_grass) * (t.stand > 0.0 ? 0.6 + 0.4 * places : 1.0) * fade;
    if (size < 0.004 || size < 0.6 * lod.x * dist) {
        return;
    }
    // high grass is dry
    float variation = mix(unit(h >> 8u), smoothstep(0.50, 0.80, group + 0.35 * (unit(h >> 8u) - 0.5)), t.is_grass);
    // at the end it has the color of the ground, so nobody sees where it begins
    t.ground = mix(t.ground, 1.0, smoothstep(is_high ? 0.80 : 0.35, is_high ? 1.0 : 0.85, end));
    h = hash(h);
    // each one changes in another distance, otherwise there would be a ring around the player
    float near = dist / grid.y * (0.8 + 0.4 * unit(h >> 4u)) * (is_high ? 0.4 : 1.0);
    uint level = near < 5.0 ? 0u : (near < 12.0 ? 1u : 2u);
    uint variant = h;
    if (t.stand > 0.0 && unit(h >> 12u) < 0.96) {
        // nearly all plants of a stand are the same species
        vec2 q = p / (2.5 * t.stand) + 0.3 * noise(p * 0.4);
        variant = hash2(ivec2(floor(q)) + int(rule.type_index) * 57);
    }
    uint mesh = (rule.type_index * NUM_VARIANTS + (variant & (NUM_VARIANTS - 1u))) * NUM_LODS + level;
    add_item(pos, size, size * sizes.z * (1.0 + t.widen * dist), h >> 8u, variation, cover.w, t, mesh);
}

// Each invocation is for one tile. Its places always have the same order, so nothing jumps when there are fewer of
// them in the distance.
void main() {
    ivec2 tile = ivec2(floor(place_eye.xz / TILE)) + ivec2(gl_GlobalInvocationID.xy) - int(grid.w);
    vec2 corner = vec2(tile) * TILE;
    vec3 center = vec3(corner.x + 0.5 * TILE, 0.0, corner.y + 0.5 * TILE);
    center.y = soil_height_at(ivec2(soil_pos(center.xz)));
    float dist = distance(center, place_eye.xyz);
    if (dist > grid.z + TILE || !is_visible(center, TILE + 0.7)) {
        return;
    }
    // most kinds of ground only have things which aren't visible from far away
    float half_dist = 0.0, range = 0.0;
    for (int i = 0; i < 5; i++) {
        vec2 dir = i == 4 ? vec2(0.0) : vec2(float(i & 1), float(i >> 1)) * 2.0 - 1.0;
        vec2 p = center.xz + 0.4 * TILE * dir;
        vec4 cover = texelFetch(sampler2D(cover_map, vs_soil_smp), ivec2(soil_pos(p)), 0);
        clutter_rule first = rules[int(cover.x * 255.0 + 0.5) * MAX_RULES];
        half_dist = max(half_dist, first.half_dist * grid.y);
        range = max(range, first.range * grid.y);
    }
    if (dist > range + TILE) {
        return;
    }
    uint seed = hash2(tile);
    vec2 start = vec2(unit(seed), unit(seed >> 11u));
    float num = CANDIDATES * TILE * TILE * grid.x, most = num * share_at(max(dist - TILE, 0.0), half_dist);
    for (int i = 0; float(i) < most; i++) {
        // evenly distributed, for each number of places
        vec2 p = corner + fract(start + float(i) * vec2(0.7548777, 0.5698403)) * TILE;
        place(p, hash(seed + uint(i)), float(i) / num);
    }
}
@end
@program clutter_place cs_clutter_place

// the arguments for the draw call, then the counters start again for the next frame
@cs cs_clutter_finish
@include_block clutter_args
layout(local_size_x=32) in;
layout(binding=21) buffer args_ssbo { clutter_args args[]; };
void main() {
    if (gl_LocalInvocationIndex == 0u) {
        args[0].num_elements = PIECE_INDICES;
        args[0].num_instances = min(args[0].num_pieces, MAX_PIECES);
        args[0].base_element = 0u;
        args[0].base_instance = 0u;
        args[0].num_items = 0u;
        args[0].num_pieces = 0u;
    }
}
@end
@program clutter_finish cs_clutter_finish

@vs vs_clutter
@glsl_options fixup_clipspace
@include_block vs_common
@include_block vs_object
struct clutter_item {
    float x, y, z;
    uint size, color, normal, axis, look;
};
layout(binding=19) readonly buffer items_ssbo { clutter_item items[]; };
out vec3 world_pos;
out vec3 vnormal;
out vec3 uv;                // z: height, 0 to 1
out vec4 tint;              // w: layer
out vec4 ground_color;      // w: variation, for grass: how dry it is
out vec4 ground_normal;     // w: ambient occlusion
out vec3 look;              // x: share of the color of the ground, y: 1 for leaves, z: how wet it is

void main() {
    load_vertex();
    clutter_item item = items[mesh_instance()];
    vec2 size = unpackUnorm2x16(item.size) * 4.0;
    vec4 color = unpackUnorm4x8(item.color), ground = unpackUnorm4x8(item.normal);
    vec4 axis = unpackUnorm4x8(item.axis), info = unpackUnorm4x8(item.look);
    float a = info.x * 6.2831853 * (255.0 / 256.0), c = cos(a), s = sin(a);
    // from the mesh to the slope
    vec3 y = normalize(axis.xyz * 2.0 - 1.0), side = normalize(vec3(y.y, -y.x, 0.0)), front = cross(side, y);
    vec3 x = side * c + front * s, z = front * c - side * s;
    vec3 scale = size.xyx, q = pos * scale, n = normal.xyz / scale;
    vec3 p = vec3(item.x, item.y, item.z) + x * q.x + y * q.y + z * q.z;
    float sway = max(normal.w, 0.0);
    p += wind_offset(p, sway * size.y * 0.22);
    // like the other plants, it's pushed aside by the player
    vec2 away = p.xz - vs_eye.xz;
    float near = 1.0 - smoothstep(0.25, 0.9, length(away));
    p.xz += normalize(away + 0.001) * near * 0.45 * sway;
    p.y -= near * 0.45 * size.y * sway;
    world_pos = p;
    vnormal = x * n.x + y * n.y + z * n.z;
    // the structure of the material is larger than on a wall
    uv = vec3(texcoord * size.x * 3.0 + color.w * 7.0, clamp(pos.y / max(axis.w, 0.01), 0.0, 1.0));
    tint = color0;
    ground_color = vec4(color.xyz * color.xyz, color.w);
    ground_normal = vec4(ground.xyz * 2.0 - 1.0, ground.w);
    look = info.yzw;
    gl_Position = to_clip(p);
}
@end

@fs fs_clutter
@include_block fs_common
@include_block fs_materials
in vec3 world_pos;
in vec3 vnormal;
in vec3 uv;
in vec4 tint;
in vec4 ground_color;
in vec4 ground_normal;
in vec3 look;
out vec4 frag_color;

const vec3 LUM = vec3(0.3, 0.6, 0.1);
const vec3 DRY = vec3(0.150, 0.118, 0.062);

// the same light as in fs_plant
vec3 leaf_light(vec3 color, vec3 n, vec3 up, vec3 v, float height, float shadow) {
    const float FOOT = 0.75;
    n = normalize((dot(n, v) < 0.0 ? -n : n) + up * 0.6);
    float ao = mix(0.30, 1.25, smoothstep(0.0, 0.8, height)), high = smoothstep(0.0, 0.7, height);
    float nl = dot(n, sun_dir.xyz), direct = max(nl * 0.88 + 0.12, 0.0) * mix(0.32, 1.18, ao);
    // the sun shines through the leaves
    direct += 0.14 * ao * pow(max(dot(-v, sun_dir.xyz), 0.0), 4.0);
    direct = mix(FOOT * ground_light(up, 1.0), direct, high);
    vec3 sky = mix(FOOT * ambient_light(up) * ground_normal.w, ambient_light(n) * (0.24 + 1.30 * ao), high);
    float shine = 0.035 * high * ao * max(nl, 0.0) * pow(max(dot(n, normalize(v + sun_dir.xyz)), 0.0), 14.0);
    shadow = mix(0.06 * high, 1.0, shadow);
    return color * (sun_color.xyz * shadow * direct + sky) + sun_color.xyz * shadow * shine;
}

vec3 solid_light(vec3 color, vec3 n, vec3 up, float height, float shadow) {
    // it's dark where it touches the ground
    float ao = mix(0.50, 1.0, smoothstep(0.0, 0.6, height)) * mix(ground_normal.w, 1.0, 0.5 * height);
    n = normalize(mix(up, n, 0.3 + 0.5 * smoothstep(0.0, 0.3, height)));
    return color * (sun_color.xyz * max(dot(n, sun_dir.xyz), 0.0) * shadow * (0.5 + 0.5 * ao) + ambient_light(n) * ao);
}

void main() {
    vec3 up = normalize(ground_normal.xyz), v = normalize(eye.xyz - world_pos), n = normalize(vnormal);
    float layer = tint.w * 255.0, variation = ground_color.w, height = uv.z;
    vec3 color, like_ground;
    // the material is sampled for all, derivatives aren't allowed in a branch
    vec3 texel = to_lin(texture(sampler2DArray(material_color, repeat_smp), vec3(uv.xy / 2.5, min(layer, 29.0))).xyz);
    if (layer > 253.5) {
        // MESH_PLAIN
        color = tint.xyz * tint.xyz * (0.7 + 0.6 * variation);
        like_ground = look.y > 0.5 ? mix(ground_color.xyz * tint.xyz * 2.0, DRY, 0.65 * variation)
            : ground_color.xyz * (0.8 + 0.4 * variation);
    } else {
        vec3 average = to_lin(textureLod(sampler2DArray(material_color, repeat_smp), vec3(0.5, 0.5, layer), 12.0).xyz);
        // a small stone would be black if it only gets one of the cracks in the texture
        float structure = clamp(dot(texel, LUM) / max(dot(average, LUM), 0.01), 0.80, 1.40);
        color = average * structure * tint.xyz * 2.0 * (0.75 + 0.8 * variation);
        like_ground = ground_color.xyz * structure * (0.75 + 0.6 * variation);
    }
    color = mix(color, like_ground, look.x) * mix(1.0, 0.55, look.z);
    float foot = look.y > 0.5 ? mix(0.10, 0.6, look.x) : 0.25;
    color = mix(ground_color.xyz, color, 0.15 + 0.85 * smoothstep(0.0, foot, height));
    float shadow = sun_shadow(world_pos, up);
    vec3 lit = look.y > 0.5 ? leaf_light(color, n, up, v, height, shadow) : solid_light(color, n, up, height, shadow);
    frag_color = finish(lit, world_pos);
}
@end
@program clutter vs_clutter fs_clutter
