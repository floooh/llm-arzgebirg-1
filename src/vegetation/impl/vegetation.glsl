// LLM maintained
@include ../../render/common.glsl

@block leaf_ao
// the average should be about 1
float leaf_ao(float ao) {
    return 0.25 + 1.05 * ao;
}
@end

@block fs_transition
// Transition between two levels of detail. 0 to 1: this one appears, 1 to 2: it disappears. Both levels have the same
// pattern, so a pixel always belongs to exactly one of them. Alpha-to-coverage can't do that.
void transition(float fade) {
    float d = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    if (fade < 1.0 ? d >= fade : d < fade - 1.0) {
        discard;
    }
}
@end

@block fs_foliage
// for things which become transparent, 0 is invisible
float dither(float fade) {
    float d = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    // most of it is done by alpha-to-coverage, the pattern only hides the few steps between
    float a = clamp(fade * 1.3 - d * 0.3, 0.0, 1.0);
    if (a <= 0.01) {
        discard;
    }
    return a;
}

// for alpha-to-coverage, the edges are always about one pixel wide
float coverage(float a) {
    return clamp((a - 0.5) / max(fwidth(a), 0.0001) + 0.5, 0.0, 1.0);
}

// Leaves which are seen from the edge would show that they are painted on polygons.
float facing(vec3 wp, vec3 v) {
    vec3 n = cross(dFdx(wp), dFdy(wp));
    return smoothstep(0.06, 0.34, abs(dot(n, v)) / max(length(n), 1e-8));
}

// The direction of the texture is calculated from the derivatives, there are no tangents in the mesh.
vec3 bump(vec3 n, vec3 wp, vec2 uv, vec2 map) {
    vec3 px = dFdx(wp), py = dFdy(wp);
    vec2 tx = dFdx(uv), ty = dFdy(uv);
    vec3 a = cross(py, n), b = cross(n, px);
    vec3 t = a * tx.x + b * ty.x, s = a * tx.y + b * ty.y;
    // y goes down in some backends
    float k = sign(dot(cross(px, py), n)) / sqrt(max(max(dot(t, t), dot(s, s)), 1e-16));
    vec2 m = (map * 2.0 - 1.0) * k;
    return normalize(n + t * m.x + s * m.y);
}

// soft: see soft_sun_shadow(), gloss: x is the strength, y is higher for smaller highlights
vec3 light_leaves(vec3 color, vec3 n, vec3 wp, vec3 shadow_pos, float soft, float ao, float through, vec2 gloss) {
    vec3 v = normalize(eye.xyz - wp);
    // from below, only the dark side is visible
    n = normalize(n - 0.9 * v * min(dot(n, v), 0.0));
    // a shadow between leaves is never completely dark
    float shadow = mix(0.06, 1.0, soft_sun_shadow(shadow_pos, n, soft));
    float nl = dot(n, sun_dir.xyz);
    float direct = max(nl * 0.88 + 0.12, 0.0);
    // light which shines through the leaves
    float back = through * (0.15 * max(-nl, 0.0) + 0.35 * pow(max(dot(-v, sun_dir.xyz), 0.0), 4.0));
    // leaves have a smooth surface which reflects the sky
    float shine = gloss.x * pow(max(dot(n, normalize(v + sun_dir.xyz)), 0.0), gloss.y);
    vec3 sun = sun_color.xyz * shadow;
    vec3 c = color * (sun * direct * mix(0.32, 1.18, ao) + ambient_light(n) * (0.24 + 1.30 * ao));
    return c + color * vec3(1.02, 1.16, 0.6) * sun * back * ao + sun * shine * ao * max(nl, 0.0);
}
@end

//=== differences between trees, see forest_tree_t =============================
// needs inst_look
@block vs_tree_look
vec3 tree_tint() {
    return inst_look.xyz * 1.5;
}

// negative: mirrored
float tree_width() {
    return inst_look.w * 4.0 - 2.0;
}
@end

//=== trees as meshes ==========================================================
@block vs_tree_instance
// instance_t in vegetation.c
#if COMPUTE
struct tree_inst_t {
    float x, y, z, scale, sin_turn, cos_turn, fade;
    uint look;
};
layout(binding=19) readonly buffer tree_insts_ssbo { tree_inst_t tree_insts[]; };
vec4 inst_pos, inst_look;
vec3 inst_data;
void load_instance() {
    tree_inst_t i = tree_insts[mesh_instance()];
    inst_pos = vec4(i.x, i.y, i.z, i.scale);
    inst_data = vec3(i.sin_turn, i.cos_turn, i.fade);
    inst_look = unpackUnorm4x8(i.look);
#ifdef DEBUG_VIEW
    debug_copy(i.x, i.z);
#endif
}
#else
layout(location=4) in vec4 inst_pos;    // w: scale
layout(location=5) in vec3 inst_data;   // xy: rotation, z: see transition()
layout(location=6) in vec4 inst_look;   // tint and width
void load_instance() { }
#endif
@end

@block vs_tree_pos

vec3 rotate(vec3 p) {
    return vec3(p.x * inst_data.y + p.z * inst_data.x, p.y, -p.x * inst_data.x + p.z * inst_data.y);
}

vec3 tree_pos() {
    float w = tree_width();
    vec3 p = inst_pos.xyz + rotate(pos * vec3(w, 1.0, abs(w))) * inst_pos.w;
    // the whole tree bends, and the branches also move on their own
    float h = pos.y * inst_pos.w;
    return p + wind_offset(inst_pos.xyz, h * h * 0.0004) + wind_offset(p * 1.7, max(normal.w, 0.0) * 0.12);
}
@end

@block tree_vertex
@include_block vs_common
@include_block vs_object
@include_block vs_tree_instance
@include_block vs_tree_look
@include_block vs_tree_pos
VARYING vec3 world_pos;
VARYING vec3 vnormal;
VARYING vec2 uv;
VARYING vec4 tint;
VARYING float layer;
VARYING float fade;
VARYING float height;           // above the ground
void main() {
    load_vertex();
    load_instance();
    vec3 wp = tree_pos();
    height = pos.y * inst_pos.w;
    world_pos = wp;
    float w = tree_width();
    vnormal = rotate(normal.xyz / vec3(w, 1.0, abs(w)));
    uv = texcoord;
    layer = color0.w * 255.0;
    // the hue of the bark
    vec3 bark = color0.xyz / max(color0.x, 0.01);
    tint = vec4(layer > 254.0 ? tree_tint() : bark, color0.x * 2.0);
    fade = inst_data.z;
    gl_Position = to_clip(wp);
}
@end
@vs vs_tree
@glsl_options fixup_clipspace
@include_block tree_vertex
@end
@vs vs_tree_debug
@glsl_options fixup_clipspace
#define DEBUG_VIEW
@include_block tree_vertex
@end

@fs fs_tree
@include_block fs_common
@include_block fs_transition
@include_block fs_materials
@include_block fs_soil
@include_block leaf_ao
@include_block fs_foliage
layout(binding=5) uniform texture2D foliage_map;
layout(binding=6) uniform texture2D foliage_normal;     // XY: normal, Z: ambient occlusion
layout(binding=4) uniform sampler foliage_smp;
in vec3 world_pos;
in vec3 vnormal;
in vec2 uv;
in vec4 tint;
in float layer;
in float fade;
in float height;
out vec4 frag_color;

void main() {
    transition(fade);
    float a = 1.0;
    vec3 n = normalize(vnormal);
    vec3 v = normalize(eye.xyz - world_pos);
    vec3 color;
    if (layer > 254.0) {
        // about half of the pixels are transparent, so read nothing else before that's known
        vec4 c = texture(sampler2D(foliage_map, foliage_smp), uv);
        // branches in front of the camera would hide everything
        a *= dither(smoothstep(0.6, 2.6, distance(eye.xyz, world_pos)));
        a *= coverage(c.w * facing(world_pos, v));
        if (a <= 0.01) {
            discard;
        }
        vec3 leaf = texture(sampler2D(foliage_normal, foliage_smp), uv).xyz;
        // some light gets through the outer leaves
        vec3 inside = world_pos + sun_dir.xyz * 0.18;
        n = bump(n, world_pos, uv, (leaf.xy - 0.5) * 1.5 + 0.5);
        float ao = tint.w * leaf_ao(leaf.z);
        // A card with leaves would throw a hard shadow with straight edges on the next one. Less near the ground,
        // otherwise a bush would be too bright inside.
        float soft = clamp(0.15 * height, 0.0, 2.0);
        color = light_leaves(to_lin(c.xyz) * tint.xyz, n, world_pos, inside, soft, ao, 1.0, vec2(0.018, 24.0));
    } else {
        // bark and stone, with moss on the upper side, and at the lower end of the trunk in the north
        vec4 b = texture(sampler2DArray(material_color, repeat_smp), vec3(uv, min(layer, 21.0)));
        vec3 albedo = to_lin(b.xyz) * tint.xyz;
        vec4 relief = texture(sampler2DArray(material_normal, repeat_smp), vec3(uv, min(layer, 21.0)));
        n = bump(n, world_pos, uv, relief.xy);
        // the round stones in the streams have the texture of plaster
        bool pebble = layer == 8.0, stone = layer == 4.0 || pebble;
        if (pebble) {
            float spots = vnoise(world_pos.xz * 27.0 + world_pos.y * 21.0);
            albedo *= 0.03 + 0.11 * vnoise(world_pos.xz * 1.7) + 0.06 * spots;
        }
        float up = stone ? n.y : min(n.y, 0.35);
        float moss = smoothstep(0.45, 0.85,
            up * 0.7 + n.z * -0.35 + 0.5 * vnoise(world_pos.xz * 3.0 + world_pos.y * 2.0));
        moss *= stone ? (pebble ? 0.6 : 1.0) : smoothstep(2.8, 0.2, height);
        albedo = mix(albedo, vec3(0.026, 0.036, 0.013), moss * 0.7) * relief.z;
        float shadow = sun_shadow(world_pos, n), ao = tint.w;
        shadow *= min(tint.w * 1.15, 1.0);
        if (!pebble) {
            blend_soil(world_pos, albedo, n, ao);
        }
        color = albedo * (sun_color.xyz * shadow * max(dot(n, sun_dir.xyz), 0.0) + ambient_light(n) * ao);
    }
    frag_color = vec4(finish(color, world_pos).xyz, a);
}
@end
@program tree vs_tree fs_tree

@vs vs_tree_shadow
@glsl_options fixup_clipspace
@include_block vs_common
@include_block vs_object
@include_block vs_tree_instance
@include_block vs_tree_look
@include_block vs_tree_pos
out vec2 uv;
out float is_leaf;
out float fade;
void main() {
    load_vertex();
    load_instance();
    uv = texcoord;
    fade = inst_data.z;
    is_leaf = color0.w > 0.999 ? 1.0 : 0.0;
    gl_Position = to_clip(tree_pos());
}
@end
@fs fs_tree_shadow
@include_block fs_transition
layout(binding=5) uniform texture2D foliage_map;
layout(binding=4) uniform sampler foliage_smp;
in vec2 uv;
in float is_leaf;
in float fade;
void main() {
    transition(fade);
    if (is_leaf > 0.5 && texture(sampler2D(foliage_map, foliage_smp), uv).w < 0.5) {
        discard;
    }
}
@end
@program tree_shadow vs_tree_shadow fs_tree_shadow

//=== baking the impostors =====================================================
@vs vs_bake
@glsl_options fixup_clipspace
layout(binding=0) uniform bake_params {
    mat4 bake_view;         // rotation
    vec4 bake_scale;        // xyz: to clip space, w: offset in y
};
in vec3 pos;
in vec4 normal;
in vec2 texcoord;
in vec4 color0;
out vec3 vnormal;
out vec2 uv;
out float ao;
out float layer;
out vec3 tint;
void main() {
    tint = sqrt(color0.xyz / max(color0.x, 0.01));
    vec3 p = (bake_view * vec4(pos, 1.0)).xyz;
    vnormal = (bake_view * vec4(normal.xyz, 0.0)).xyz;
    uv = texcoord;
    ao = color0.x * 2.0;
    layer = color0.w * 255.0;
    gl_Position = vec4(p.x * bake_scale.x, p.y * bake_scale.y + bake_scale.w, 0.5 - p.z * bake_scale.z, 1.0);
}
@end
@fs fs_bake
@include_block fs_materials
@include_block leaf_ao
layout(binding=5) uniform texture2D foliage_map;
layout(binding=6) uniform texture2D foliage_normal;
layout(binding=4) uniform sampler foliage_smp;
in vec3 vnormal;
in vec2 uv;
in float ao;
in float layer;
in vec3 tint;
layout(location=0) out vec4 out_color;
layout(location=1) out vec4 out_normal;
void main() {
    vec4 c = texture(sampler2D(foliage_map, foliage_smp), uv);
    vec4 b = texture(sampler2DArray(material_color, repeat_smp), vec3(uv, min(layer, 21.0)));
    float relief = texture(sampler2DArray(material_normal, repeat_smp), vec3(uv, min(layer, 21.0))).z;
    vec3 color = layer > 254.0 ? c.xyz : min(b.xyz * tint, 1.0);
    if (layer > 254.0 && c.w < 0.5) {
        discard;
    }
    out_color = vec4(color, 1.0);
    float leaf = leaf_ao(texture(sampler2D(foliage_normal, foliage_smp), uv).z);
    // light_leaves() is too bright for bark, with this value it looks the same as in the mesh
    float k = layer > 254.0 ? leaf : 0.5 * relief;
    out_normal = vec4(normalize(vnormal) * 0.5 + 0.5, clamp(ao * k, 0.0, 1.0));
}
@end
@program bake vs_bake fs_bake

@vs vs_downsample
out vec2 uv;
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    uv = p;
    #if !SOKOL_GLSL
        uv.y = 1.0 - uv.y;
    #endif
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
@end
@fs fs_downsample
layout(binding=0) uniform texture2D src_color;
layout(binding=1) uniform texture2D src_normal;
layout(binding=0) uniform sampler src_smp;
layout(binding=0) uniform downsample_params {
    vec4 pixel;             // xy: size of a source pixel, 0 for a copy, z: brightness of the alpha channel
};
in vec2 uv;
layout(location=0) out vec4 out_color;
layout(location=1) out vec4 out_normal;
void main() {
    // the weight of transparent pixels is not zero, so that the color is valid everywhere
    vec4 c = vec4(0.0), n = vec4(0.0);
    float sum = 0.0;
    for (int i = 0; i < 4; i++) {
        vec2 p = uv + (vec2(float(i & 1), float(i >> 1)) - 0.5) * pixel.xy;
        vec4 s = textureLod(sampler2D(src_color, src_smp), p, 0.0);
        float w = s.w + 0.001;
        c += vec4(s.xyz * w, s.w);
        n += textureLod(sampler2D(src_normal, src_smp), p, 0.0) * w;
        sum += w;
    }
    out_color = vec4(c.xyz / sum, clamp(c.w * 0.25 * pixel.z, 0.0, 1.0));
    out_normal = n / sum;
}
@end
@program downsample vs_downsample fs_downsample

//=== impostors ================================================================
@block vs_impostor_common
layout(binding=2) uniform impostor_params {
    vec4 range;             // x: start for high trees, y: width of the transition, z: end, w: density
    // xy: horizontal direction to the sun, z: 0 if close trees are meshes in this shadow map, w: width of the
    // transition
    vec4 light_dir;
    vec4 thick;             // x: 1 if crowns have a thickness in this shadow map, see fs_impostor_shadow
    vec4 size[32];          // for each variant. xy: size of the image, z: closer trees cast shadows as mesh
};
// inst_data: variant, turn, scale, rank

const int num_views = 4;
const int SHAPE_VERTS = 4;
const vec2 corners[4] = vec2[4](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 1));

// width and height of the image, the last one is empty
vec2 inst_extent() {
    return size[min(int(inst_data.x), 31)].xy * float(inst_data.z) * (2.0 / 255.0);
}

// the density gets lower in the distance, the other trees get a bit wider
float inst_size(float dist) {
    float rank = float(inst_data.w) / 255.0;
    float keep = mix(1.0, range.w, smoothstep(range.z * 0.2, range.z * 0.75, dist));
    float s = smoothstep(keep + 0.04, keep - 0.04, rank * 0.95 + 0.02) * mix(1.25, 1.0, keep);
    return s * (1.0 - smoothstep(range.z * 0.74, range.z, dist));
}

// The left half of the texture has the horizontal views, the same ones from above are in the right half.
vec2 cell_uv(int view, vec2 corner) {
    corner.x = tree_width() < 0.0 ? 1.0 - corner.x : corner.x;
    int cell = int(inst_data.x) * num_views + view;
    vec2 p = vec2(corner.x, 1.0 - corner.y) * 0.985 + 0.0075;
    vec2 res = (vec2(float(cell & 15), float(cell >> 4)) + p) / vec2(32.0, 8.0);
    #if SOKOL_GLSL
        // the image was rendered, so it's upside down in GL
        res.y = 1.0 - res.y;
    #endif
    return res;
}

// 0 to 4: which side of the tree is seen from this direction
float view_angle(vec2 dir) {
    float a = atan(dir.x, dir.y) / 6.2831853 - float(inst_data.y) / 256.0;
    return fract(tree_width() < 0.0 ? -a : a) * float(num_views);
}
@end

@block impostor_vertex
@include_block vs_common
@include_block vs_tile
@include_block vs_tree_look
@include_block vs_impostor_common
VARYING vec3 world_pos;
VARYING vec4 uv;
VARYING vec3 right;
VARYING vec3 tint;
VARYING vec4 info;              // x: transition to meshes, y: between two views, z: to the view from above, w: mirrored
VARYING vec3 crown;             // xy: position in the crown, -1 to 1, z: its radius in meters
void main() {
    vec2 corner = corners[load_item(SHAPE_VERTS)];
    vec3 d = vs_eye.xyz - inst_pos;
    float dist = length(d);
    vec2 extent = inst_extent() * inst_size(dist);
    // the same as mesh_part() in vegetation.c
    float part = clamp(inst_extent().y / 20.0, 0.625, 1.0);
    float fade = clamp((dist - part * range.x) / (part * range.y), 0.0, 1.0);
    vec2 h = normalize(d.xz + vec2(0.0001, 0.0));
    right = vec3(h.y, 0.0, -h.x);
    // turned around the center, but not completely when the camera is directly above
    float s = clamp(d.y / dist, 0.0, 0.8);
    vec3 up = vec3(-h.x * s, sqrt(1.0 - s * s), -h.y * s);
    float width = tree_width();
    vec3 wp = inst_pos + right * (corner.x - 0.5) * abs(width) * extent.x + up * (corner.y - 0.5) * extent.y;
    wp.y += 0.48 * extent.y;
    wp += wind_offset(inst_pos, corner.y * corner.y * extent.y * extent.y * 0.0004);
    if (fade <= 0.0 || extent.y < 0.05) {
        wp = inst_pos;
    }
    world_pos = wp;
    float a = view_angle(h) + 0.5;
    float side = fract(a);
    int view = int(floor(a)) & 3;
    uv.xy = cell_uv(view, corner);
    uv.zw = cell_uv(side < 0.5 ? (view + 3) & 3 : (view + 1) & 3, corner);
    float t = side < 0.5 ? 0.5 - side : side - 0.5;
    // not at the same distance for all trees, otherwise the transition would be visible as a line in the forest
    float above = 0.16 + 0.14 * inst_look.x;
    info = vec4(fade, 0.5 * smoothstep(0.30, 0.5, t), smoothstep(above, above + 0.12, s),
        sign(width));
    crown = vec3(2.0 * corner.x - 1.0, (corner.y - 0.55) / 0.48, 0.45 * abs(width) * extent.x);
    tint = tree_tint();
    gl_Position = to_clip(wp);
}
@end
@vs vs_impostor
@glsl_options fixup_clipspace
@include_block impostor_vertex
@end
@vs vs_impostor_debug
@glsl_options fixup_clipspace
#define DEBUG_VIEW
@include_block impostor_vertex
@end

@fs fs_impostor
@include_block fs_common
@include_block fs_transition
@include_block fs_foliage
layout(binding=5) uniform texture2D impostor_color;
layout(binding=6) uniform texture2D impostor_normal;
layout(binding=4) uniform sampler impostor_smp;
in vec3 world_pos;
in vec4 uv;
in vec3 right;
in vec3 tint;
in vec4 info;
in vec3 crown;
out vec4 frag_color;
void main() {
    transition(info.x);
    float d = fract(52.9829189 * fract(dot(gl_FragCoord.xy + 5.3, vec2(0.06711056, 0.00583715))));
    // the gradients are the same for both
    vec2 dx = dFdx(uv.xy), dy = dFdy(uv.xy);
    vec2 p = d < info.y ? uv.zw : uv.xy;
    float d2 = fract(52.9829189 * fract(dot(gl_FragCoord.xy + 47.7, vec2(0.00583715, 0.06711056))));
    bool above = d2 < info.z;
    p.x += above ? 0.5 : 0.0;
    vec4 c = textureGrad(sampler2D(impostor_color, impostor_smp), p, dx, dy);
    vec4 nm = textureGrad(sampler2D(impostor_normal, impostor_smp), p, dx, dy);
    float a = clamp((c.w - 0.42) * 3.0 + 0.5, 0.0, 1.0);
    if (a < 0.05) {
        discard;
    }
    vec3 ln = normalize(nm.xyz * 2.0 - 1.0);
    // the camera which was used for the image, sine and cosine of 35 degrees
    vec2 e = above ? vec2(0.5736, 0.8192) : vec2(0.0, 1.0);
    vec3 front = vec3(-right.z * e.y, e.x, right.x * e.y);
    vec3 up = vec3(right.z * e.x, e.y, -right.x * e.x);
    vec3 n = normalize(right * ln.x * info.w + up * ln.y + front * ln.z);
    // The surface of the tree is in front of the image, this is important for the shadow. With the normals of the
    // image, there would be a dark spot at each bunch of leaves.
    vec3 surface = world_pos + front * crown.z * sqrt(max(1.0 - dot(crown.xy, crown.xy), 0.0));
    vec3 color = light_leaves(to_lin(c.xyz) * tint, n, world_pos, surface, 0.0, nm.w, 0.7, vec2(0.007, 6.0));
    frag_color = vec4(finish(color, world_pos).xyz, a);
}
@end
@program impostor vs_impostor fs_impostor

// turned towards the sun
@vs vs_impostor_shadow
@glsl_options fixup_clipspace
@include_block vs_common
@include_block vs_tile
@include_block vs_tree_look
@include_block vs_impostor_common
out vec2 uv;
out float fade;
out vec3 crown;             // xy: position in the crown, -1 to 1, z: its radius as depth
void main() {
    vec2 corner = corners[load_item(SHAPE_VERTS)];
    float dist = distance(vs_eye.xyz, inst_pos);
    vec2 image = inst_extent();
    float shadow_start = size[min(int(inst_data.x), 31)].z + light_dir.z;
    // the same limit as in collect_near()
    fade = clamp((dist - shadow_start - 0.6 * image.y) / light_dir.w, 0.0, 1.0);
    vec2 extent = fade <= 0.0 ? vec2(0.0) : image * inst_size(dist);
    vec2 h = light_dir.xy;
    vec3 r = vec3(h.y, 0.0, -h.x);
    vec3 wp = inst_pos + r * (corner.x - 0.5) * abs(tree_width()) * extent.x;
    wp.y += (corner.y - 0.02) * extent.y;
    uv = cell_uv(int(floor(view_angle(h) + 0.5)) & 3, corner);
    float radius = 0.45 * abs(tree_width()) * extent.x;
    float depth_per_meter = length(vec3(view_proj[0].z, view_proj[1].z, view_proj[2].z));
    crown = vec3(2.0 * corner.x - 1.0, (corner.y - 0.55) / 0.48, radius * thick.x * depth_per_meter);
    gl_Position = to_clip(wp);
}
@end
@fs fs_impostor_shadow
@include_block fs_transition
layout(binding=5) uniform texture2D impostor_color;
layout(binding=4) uniform sampler impostor_smp;
in vec2 uv;
in float fade;
in vec3 crown;
void main() {
    transition(fade);
    if (texture(sampler2D(impostor_color, impostor_smp), uv).w < 0.45) {
        discard;
    }
    // Without a thickness, a tree is bright in front of the image and dark behind it, with a straight line in between.
    // So the depth of each pixel is somewhere in the round crown. The filter of the shadow map mixes them, and leaves
    // get darker the deeper they are in the crown. The pattern has all depths in each group of 3x3 pixels.
    float d = fract(52.9829189 * fract(dot(gl_FragCoord.yx, vec2(0.06711056, 0.00583715))));
    float depth = crown.z * sqrt(max(1.0 - dot(crown.xy, crown.xy), 0.0));
    gl_FragDepth = gl_FragCoord.z + (2.0 * d - 1.0) * depth;
}
@end
@program impostor_shadow vs_impostor_shadow fs_impostor_shadow

// a soft dark spot on the ground below the tree, see open_sky()
@vs vs_impostor_ground
@glsl_options fixup_clipspace
@include_block vs_common
@include_block vs_tile
@include_block vs_tree_look
@include_block vs_impostor_common
out vec2 uv;
void main() {
    uv = corners[load_item(SHAPE_VERTS)] * 2.0 - 1.0;
    float extent = inst_extent().x * inst_size(distance(vs_eye.xyz, inst_pos));
    // at least as large as a pixel
    float radius = extent > 0.05 ? max(0.70 * extent * abs(tree_width()), 2.0) : 0.0;
    gl_Position = to_clip(inst_pos + vec3(uv.x, 0.0, uv.y) * radius);
}
@end
@fs fs_impostor_ground
in vec2 uv;
out vec4 frag_color;
void main() {
    float d = max(1.0 - dot(uv, uv), 0.0);
    frag_color = vec4(1.0 - 0.6 * d);
}
@end
@program impostor_ground vs_impostor_ground fs_impostor_ground

//=== grass and other small plants =============================================
@block plant_vertex
@include_block vs_common
@include_block value_noise
@include_block vs_tile
@include_block vs_soil
layout(binding=2) uniform plant_params {
    vec4 plant_range;       // x: end, yz: first and last cell with grain, w: first cell with herbs
};
// inst_data: cell, turn, width, height in 1/64 meters
// inst_look: xyz: color of the ground, w: rank, or the slope of the ground for herbs
VARYING vec3 world_pos;
VARYING vec2 uv;
VARYING vec4 tint;              // w: height, 0 to 1
VARYING vec3 ground_color;
VARYING vec3 ground_normal;
VARYING vec2 light;             // x: below the trees, y: 1 for distant grain, it has the color of the raised terrain

// Two planes with 6 vertices, see plants_init(). xy: position on the plane, z: direction of the plane, w: lean
const int SHAPE_VERTS = 12;
vec4 shape_vertex(int i) {
    int plane = i / 6, k = i % 6;
    float x = (k & 1) == 1 ? 0.5 : -0.5;
    return vec4(x, 0.5 * float(k / 2), 1.57079633 * float(plane), plane == 1 ? -0.22 : 0.22);
}

void main() {
    vec4 shape = shape_vertex(load_item(SHAPE_VERTS));
    float dist = distance(vs_eye.xyz, inst_pos);
    int cell = int(inst_data.x) & 63;
    float w = float(inst_data.z) / 64.0, h = float(inst_data.w) / 64.0;
    // plant_reach() in plants.c must be the same as this limit
    bool herb = cell >= int(plant_range.w);
    float limit = plant_range.x * (herb ? 1.0 : 0.35 + 0.65 * inst_look.w), start = limit * 0.72;
    // Grain grows while it's still hidden in the raised terrain, so the top of the field always has the same height.
    // Stubble is the same plant, but there the terrain isn't raised.
    bool grain = cell >= int(plant_range.y) && cell <= int(plant_range.z) && h > 0.3;
    vec2 lean = vec2(0.0);
    if (grain) {
        limit = plant_range.x * mix(CROP_FULL + 0.12, 1.0, inst_look.w);
        start = limit - 0.12 * plant_range.x;
        // the wind and the rain press it down here and there, always a whole patch in the same direction
        float dir = 12.0 * vnoise(inst_pos.xz * 0.035 + 9.0);
        float down = smoothstep(0.66, 0.82, vnoise(inst_pos.xz * 0.11) * 0.7 + vnoise(inst_pos.xz * 0.37) * 0.3);
        lean = vec2(cos(dir), sin(dir)) * mix(0.12, 0.75, down) * h;
        h *= 1.0 - 0.45 * down;
    }
    float size = 1.0 - smoothstep(start, limit, dist);
    w *= size > 0.0 ? 0.4 + 0.6 * size : 0.0;
    h *= size;
    float a = shape.z + float(inst_data.y) * (6.2831853 / 256.0);
    vec2 d = vec2(cos(a), sin(a));
    vec2 side = d * shape.x * w + vec2(-d.y, d.x) * (shape.w * shape.y * w + 0.10 * w);
    side += lean * shape.y * shape.y * size;
    vec3 p = inst_pos + vec3(side.x, shape.y * h, side.y);
    p += wind_offset(p, shape.y * shape.y * h * 0.16);
    world_pos = p;
    light.x = 1.0 - 0.6 * float(inst_data.x >> 6u) / 3.0;
    light.y = grain ? smoothstep(0.25, 0.65, dist / plant_range.x) : 0.0;
    vec2 t = vec2(shape.x + 0.5, 1.0 - shape.y) * 0.976 + 0.012;
    uv = (vec2(float(cell % 6), float(cell / 6)) + t) / 6.0;
    tint = vec4(inst_look.xyz * inst_look.xyz, shape.y);
    ground_color = tint.xyz;
    ground_normal = vec3(0.0, 1.0, 0.0);
    if (herb) {
        int slope = int(inst_look.w * 255.0 + 0.5);     // pack_slope()
        ground_normal = normalize(vec3(float(slope & 15) - 8.0, 6.0, float(slope >> 4) - 8.0));
    }
    ground_below(inst_pos.xz, ground_color, ground_normal);
    gl_Position = to_clip(p);
}
@end
@vs vs_plant
@glsl_options fixup_clipspace
@include_block plant_vertex
@end
@vs vs_plant_debug
@glsl_options fixup_clipspace
#define DEBUG_VIEW
@include_block plant_vertex
@end
@fs fs_plant
@include_block fs_common
@include_block fs_foliage
@include_block leaf_ao
layout(binding=5) uniform texture2D foliage_map;
layout(binding=6) uniform texture2D foliage_normal;
layout(binding=4) uniform sampler foliage_smp;
in vec3 world_pos;
in vec2 uv;
in vec4 tint;
in vec3 ground_color;
in vec3 ground_normal;
in vec2 light;
out vec4 frag_color;
void main() {
    vec4 c = texture(sampler2D(foliage_map, foliage_smp), uv);
    float a = coverage(c.w);
    if (a <= 0.01) {
        discard;
    }
    vec3 color = to_lin(c.xyz);
    float l = dot(color, vec3(0.3, 0.6, 0.1)), g = dot(tint.xyz, vec3(0.3, 0.6, 0.1));
    vec3 tinted = tint.xyz * clamp(l / max(g, 0.01) * 0.75, 0.2, mix(1.8, 0.9, light.y));
    color = mix(ground_color, mix(color, tinted, 0.5 + 0.4 * light.y), 0.15 + 0.85 * smoothstep(0.0, 0.5, tint.w));
    vec3 leaf = texture(sampler2D(foliage_normal, foliage_smp), uv).xyz;
    float ao = mix(0.30, 1.45, smoothstep(0.0, 0.8, tint.w)) * leaf_ao(leaf.z) * light.x;
    // At its foot, a plant has the light of the ground, and higher up more and more the light of leaves. So there's no
    // hard contrast between them when the sun is low. The foot is a bit darker, otherwise a meadow looks flat at noon.
    const float FOOT = 0.75;
    vec3 up = normalize(ground_normal), v = normalize(eye.xyz - world_pos);
    vec3 n = bump(up, world_pos, uv, (leaf.xy - 0.5) * 0.7 + 0.5);
    float high = smoothstep(0.0, 0.7, tint.w), nl = dot(n, sun_dir.xyz);
    float direct = max(nl * 0.88 + 0.12, 0.0) * mix(0.32, 1.18, ao);
    // the sun shines through the leaves
    direct += 0.14 * ao * pow(max(dot(-v, sun_dir.xyz), 0.0), 4.0);
    direct = mix(FOOT * ground_light(up, 1.0), direct, high);
    vec3 sky = mix(FOOT * ambient_light(up) * light.x, ambient_light(n) * (0.24 + 1.30 * ao), high);
    float shine = 0.035 * high * ao * max(nl, 0.0) * pow(max(dot(n, normalize(v + sun_dir.xyz)), 0.0), 14.0);
    float shadow = mix(0.06 * high, 1.0, sun_shadow(world_pos, up));
    vec3 lit = color * (sun_color.xyz * shadow * direct + sky) + sun_color.xyz * shadow * shine;
    frag_color = vec4(finish(lit, world_pos).xyz, a);
}
@end
@program plant vs_plant fs_plant

//=== debug view ===============================================================
@fs fs_debug
@include_block fs_common
@include_block fs_debug_view
@end
@program tree_debug vs_tree_debug fs_debug
@program impostor_debug vs_impostor_debug fs_debug
@program plant_debug vs_plant_debug fs_debug
