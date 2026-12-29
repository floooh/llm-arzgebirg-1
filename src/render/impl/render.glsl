// LLM maintained
// meshes in world space
@include ../common.glsl

//=== meshes in world space, see procgen/mesh.h ================================
@vs vs_mesh
@glsl_options fixup_clipspace
@include_block vs_common
in vec3 pos;
in vec4 normal;
in vec2 texcoord;
in vec4 color0;
out vec3 world_pos;
out vec3 vnormal;
out vec2 uv;
out vec3 tint;
out float layer;
void main() {
    vec3 wp = pos + wind_offset(pos, max(normal.w, 0.0) * 0.1);
    world_pos = wp;
    vnormal = normal.xyz;
    uv = texcoord;
    tint = color0.xyz * 2.0;
    layer = color0.w * 255.0;
    gl_Position = to_clip(wp);
}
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
    vec4 mc = texture(sampler2DArray(material_color, repeat_smp), vec3(t, min(float(l), 25.0)));
    vec4 mn = texture(sampler2DArray(material_normal, repeat_smp), vec3(t, min(float(l), 25.0)));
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
@include_block vs_common
in vec3 pos;
void main() {
    gl_Position = to_clip(pos);
}
@end
@fs fs_mesh_shadow
void main() { }
@end
@program mesh_shadow vs_mesh_shadow fs_mesh_shadow

//=== many copies of a mesh, see render_instance_t =============================
@block vs_instance
in vec3 pos;
in vec3 inst_pos;
in vec4 inst_rot;       // quaternion
in vec4 inst_scale;     // w: another part of the texture

vec3 rotate(vec3 v) {
    vec3 t = 2.0 * cross(inst_rot.xyz, v);
    return v + inst_rot.w * t + cross(inst_rot.xyz, t);
}

// the number is RENDER_MAX_SCALE
vec3 instance_scale() {
    return inst_scale.xyz * 8.0;
}

vec3 instance_pos() {
    return inst_pos + rotate(pos * instance_scale());
}
@end

@vs vs_instance_scene
@glsl_options fixup_clipspace
@include_block vs_common
@include_block vs_instance
in vec4 normal;
in vec2 texcoord;
in vec4 color0;
in vec4 inst_tint;
out vec3 world_pos;
out vec3 vnormal;
out vec2 uv;
out vec3 tint;
out float layer;
void main() {
    vec3 scale = instance_scale();
    world_pos = instance_pos();
    vnormal = rotate(normal.xyz / max(scale, vec3(0.001)));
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
@program instance vs_instance_scene fs_mesh

@vs vs_instance_shadow
@glsl_options fixup_clipspace
@include_block vs_common
@include_block vs_instance
void main() {
    gl_Position = to_clip(instance_pos());
}
@end
@program instance_shadow vs_instance_shadow fs_mesh_shadow
