// LLM maintained
// sky and meshes
@include common.glsl

@vs vs_sky
@glsl_options fixup_clipspace
out vec2 ndc;
void main() {
    ndc = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 1.0, 1.0);
}
@end

@fs fs_sky
@include_block fs_common
@include_block fs_clouds
layout(binding=2) uniform sky_params {
    vec4 cam_right;     // scaled by tan(fov/2) * aspect
    vec4 cam_up;        // scaled by tan(fov/2)
    vec4 cam_fwd;
};
in vec2 ndc;
out vec4 frag_color;

void main() {
    vec3 d = normalize(cam_fwd.xyz + cam_right.xyz * ndc.x + cam_up.xyz * ndc.y);
    float s = max(dot(d, sun_dir.xyz), 0.0);
    vec3 c = sky_with_clouds(d);
    // clouds hide the sun, this is only the size of its picture
    float open = textureLod(sampler2D(cloud_dome_b, clamp_smp), dome_uv(d), 0.0).z;
    float disc = smoothstep(0.99985, 0.99993, s) * 14.0 + 0.6 * pow(s, 700.0) + 0.12 * pow(s, 60.0);
    c += sun_color.xyz * disc * open * open;
    frag_color = vec4(hdr_encode(c * sun_color.w), 1.0);
}
@end
@program sky vs_sky fs_sky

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
