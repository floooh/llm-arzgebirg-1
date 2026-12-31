// LLM maintained
// meshes in world space
@include ../common.glsl

//=== meshes in world space, see procgen/mesh.h ================================
@block mesh_vertex
@include_block vs_common
@include_block vs_object
VARYING vec3 world_pos;
VARYING vec3 vnormal;
VARYING vec2 uv;
VARYING vec3 tint;
VARYING float layer;
void main() {
    load_vertex();
    vec3 wp = pos + wind_offset(pos, max(normal.w, 0.0) * 0.1);
    world_pos = wp;
    vnormal = normal.xyz;
    uv = texcoord;
    tint = color0.xyz * 2.0;
    layer = color0.w * 255.0;
    gl_Position = to_clip(wp);
}
@end
@vs vs_mesh
@glsl_options fixup_clipspace
@include_block mesh_vertex
@end
@vs vs_mesh_debug
@glsl_options fixup_clipspace
#define DEBUG_VIEW
@include_block mesh_vertex
@end

@fs fs_mesh
@include_block fs_common
@include_block fs_materials
@include_block fs_soil
in vec3 world_pos;
in vec3 vnormal;
in vec2 uv;
in vec3 tint;
in float layer;
out vec4 frag_color;

void main() {
    vec3 n = normalize(vnormal);
    vec3 color;
    float ao = 1.0;
    vec3 emit = vec3(0.0);
    int l = int(layer + 0.5);
    vec2 t = uv / 2.5;
    vec4 mc = texture(sampler2DArray(material_color, repeat_smp), vec3(t, min(float(l), 26.0)));
    vec4 mn = texture(sampler2DArray(material_normal, repeat_smp), vec3(t, min(float(l), 26.0)));
    vec3 dp1 = dFdx(world_pos), dp2 = dFdy(world_pos);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    // the numbers of MESH_WINDOW and MESH_PLAIN are above all materials
    if (l < 253) {
        // tangent frame from the derivatives
        vec3 p1 = cross(dp2, n), p2 = cross(n, dp1);
        vec3 tx = p1 * duv1.x + p2 * duv2.x, ty = p1 * duv1.y + p2 * duv2.y;
        float inv = inversesqrt(max(max(dot(tx, tx), dot(ty, ty)), 1e-12));
        vec2 b = mn.xy * 2.0 - 1.0;
        n = normalize(n + (tx * b.x + ty * b.y) * inv * 0.9);
        ao = mn.z;
        color = to_lin(mc.xyz) * tint;
        // dirt and moisture close to large flat areas
        color *= 0.82 + 0.36 * vnoise(world_pos.xz * 0.6 + world_pos.y * 0.7);
    } else {
        color = tint * tint * 0.25;
        if (l == 253) {
            // windows, some of them are lit in the evening
            float on = step(0.55, hash21(floor(world_pos.xz * 0.5)));
            emit = vec3(1.0, 0.52, 0.18) * 1.1 * ambient.w * on;
        }
    }
    blend_soil(world_pos, color, n, ao);
    float shadow = sun_shadow(world_pos, normalize(vnormal));
    float light = max(dot(n, sun_dir.xyz), 0.0) * shadow;
    vec3 c = color * (sun_color.xyz * light + ambient_light(n) * ao) + emit;
    frag_color = finish(c, world_pos);
}
@end
@program mesh vs_mesh fs_mesh

@vs vs_mesh_shadow
@glsl_options fixup_clipspace
#define ONLY_POS
@include_block vs_common
@include_block vs_object
void main() {
    load_vertex();
    gl_Position = to_clip(pos);
}
@end
@fs fs_mesh_shadow
void main() { }
@end
@program mesh_shadow vs_mesh_shadow fs_mesh_shadow

//=== many copies of a mesh, see object_instance_t =============================
@block vs_instance
@include_block vs_object
#if COMPUTE
struct object_inst_t {
    float x, y, z;
    uint rot_xy, rot_zw, scale_xy, scale_zw, tint;
};
layout(binding=19) readonly buffer object_insts_ssbo { object_inst_t object_insts[]; };
vec3 inst_pos;
vec4 inst_rot, inst_scale, inst_tint;
void load_instance() {
    object_inst_t i = object_insts[mesh_instance()];
    inst_pos = vec3(i.x, i.y, i.z);
    inst_rot = vec4(unpackSnorm2x16(i.rot_xy), unpackSnorm2x16(i.rot_zw));
    inst_scale = vec4(unpackUnorm2x16(i.scale_xy), unpackUnorm2x16(i.scale_zw));
    inst_tint = unpackUnorm4x8(i.tint);
#ifdef DEBUG_VIEW
    debug_copy(i.x, i.z);
#endif
}
#else
layout(location=4) in vec3 inst_pos;
layout(location=5) in vec4 inst_rot;    // quaternion
layout(location=6) in vec4 inst_scale;  // w: another part of the texture
layout(location=7) in vec4 inst_tint;   // w: slope
void load_instance() { }
#endif

vec3 rotate(vec3 v) {
    vec3 t = 2.0 * cross(inst_rot.xyz, v);
    return v + inst_rot.w * t + cross(inst_rot.xyz, t);
}

// the number is OBJECTS_MAX_SCALE
vec3 instance_scale() {
    return inst_scale.xyz * 8.0;
}

// how much y rises along x
float instance_slope() {
    return (inst_tint.w * 255.0 - 128.0) / 127.0;
}

vec3 instance_pos() {
    vec3 p = pos * instance_scale();
    p.y += instance_slope() * p.x;
    return inst_pos + rotate(p);
}
@end

@block instance_scene_vertex
@include_block vs_common
@include_block vs_instance
VARYING vec3 world_pos;
VARYING vec3 vnormal;
VARYING vec2 uv;
VARYING vec3 tint;
VARYING float layer;
void main() {
    load_vertex();
    load_instance();
    vec3 scale = instance_scale();
    world_pos = instance_pos();
    vec3 local = normal.xyz / max(scale, vec3(0.001));
    local.x -= instance_slope() * local.y;
    vnormal = rotate(local);
    // The texture isn't stretched, u and v are along two of the axes. It has 11 planks, and each copy starts at another
    // one.
    vec3 n = abs(normal.xyz);
    vec2 stretch = n.y > 0.6 ? scale.xz : (n.x > n.z ? scale.zy : scale.xy);
    uv = texcoord * stretch + vec2(floor(inst_scale.w * 10.99) * 0.22727 + 0.02, fract(inst_scale.w * 97.0) * 2.5);
    tint = color0.xyz * inst_tint.xyz * 4.0;
    layer = color0.w * 255.0;
    gl_Position = to_clip(world_pos);
}
@end
@vs vs_instance_scene
@glsl_options fixup_clipspace
@include_block instance_scene_vertex
@end
@vs vs_instance_scene_debug
@glsl_options fixup_clipspace
#define DEBUG_VIEW
@include_block instance_scene_vertex
@end
@program instance vs_instance_scene fs_mesh

@vs vs_instance_shadow
@glsl_options fixup_clipspace
#define ONLY_POS
@include_block vs_common
@include_block vs_instance
void main() {
    load_vertex();
    load_instance();
    gl_Position = to_clip(instance_pos());
}
@end
@program instance_shadow vs_instance_shadow fs_mesh_shadow

//=== debug view ===============================================================
@fs fs_debug
@include_block fs_common
@include_block fs_debug_view
@end
@program mesh_debug vs_mesh_debug fs_debug
@program instance_debug vs_instance_scene_debug fs_debug
