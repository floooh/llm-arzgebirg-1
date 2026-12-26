// LLM maintained
// sky and post processing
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
layout(binding=2) uniform sky_params {
    vec4 cam_right;     // scaled by tan(fov/2) * aspect
    vec4 cam_up;        // scaled by tan(fov/2)
    vec4 cam_fwd;
};
in vec2 ndc;
out vec4 frag_color;

void main() {
    vec3 d = normalize(cam_fwd.xyz + cam_right.xyz * ndc.x + cam_up.xyz * ndc.y);
    vec3 c = sky_color(d);
    float s = max(dot(d, sun_dir.xyz), 0.0);
    c += sun_color.xyz * (smoothstep(0.99985, 0.99993, s) * 12.0 + 0.35 * pow(s, 900.0));
    if (d.y > 0.004) {
        // clouds, lit from the side of the sun
        vec2 p = (eye.xz + d.xz / (d.y + 0.045) * 900.0) * 0.0011 + shadow_range.zw;
        float cover = 0.62 - 0.3 * shadow_range.y;
        float n = clouds(p) + 0.12 * (clouds(p * 5.0) - 0.5);
        float m = smoothstep(cover, cover + 0.22, n);
        float lit = clouds(p + sun_dir.xz * 0.10);
        float light = clamp(0.75 + (n - lit) * 2.2, 0.35, 1.25);
        vec3 cloud = sun_color.xyz * 0.30 * light + ambient_light(vec3(0, 1, 0)) * 0.62;
        // thick clouds are dark from below
        float thick = shadow_range.y * smoothstep(cover - 0.04, cover + 0.22, n);
        cloud *= mix(vec3(1.0), vec3(0.17, 0.185, 0.21), thick);
        cloud += sun_color.xyz * 0.5 * pow(s, 12.0) * (1.0 - m);
        c = mix(c, mix(cloud, horizon.xyz, exp(-d.y * 9.0)), m * smoothstep(0.004, 0.12, d.y) * 0.92);
    }
    frag_color = vec4(tonemap(c), 1.0);
}
@end
@program sky vs_sky fs_sky

//=== clouds as a texture ======================================================
@vs vs_clouds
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
@fs fs_clouds
@include_block fs_common
in vec2 uv;
out vec4 frag_color;
void main() {
    frag_color = vec4(clouds(uv * cloud_period), 0.0, 0.0, 1.0);
}
@end
@program clouds vs_clouds fs_clouds

@vs vs_post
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

@fs fs_post
layout(binding=0) uniform texture2D scene;
layout(binding=0) uniform sampler scene_smp;
layout(binding=0) uniform post_params {
    vec4 params;        // xy: size of a pixel, z: sharpening, w: 1 is a fade to black
    vec4 border;        // x: how much darker the corners are
};
in vec2 uv;
out vec4 frag_color;
void main() {
    vec3 c = texture(sampler2D(scene, scene_smp), uv).xyz;
    vec3 blur = texture(sampler2D(scene, scene_smp), uv + params.xy * vec2(0.8, 0.3)).xyz;
    blur += texture(sampler2D(scene, scene_smp), uv + params.xy * vec2(-0.8, -0.3)).xyz;
    blur += texture(sampler2D(scene, scene_smp), uv + params.xy * vec2(-0.3, 0.8)).xyz;
    blur += texture(sampler2D(scene, scene_smp), uv + params.xy * vec2(0.3, -0.8)).xyz;
    c = clamp(c + (c - blur * 0.25) * params.z, 0.0, 1.0);
    vec2 q = uv - 0.5;
    c *= 1.0 - border.x * smoothstep(0.25, 0.85, length(q));
    // slightly warm highlights and cool shadows
    float l = dot(c, vec3(0.3, 0.6, 0.1));
    c = mix(c * vec3(0.97, 0.99, 1.04), c * vec3(1.02, 1.0, 0.97), l);
    frag_color = vec4(c * (1.0 - params.w), 1.0);
}
@end
@program post vs_post fs_post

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
    gl_Position = view_proj * vec4(wp, 1.0);
}
@end

@fs fs_mesh
@include_block fs_common
@include_block fs_materials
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
    vec4 mc = texture(sampler2DArray(material_color, repeat_smp), vec3(t, min(float(l), 21.0)));
    vec4 mn = texture(sampler2DArray(material_normal, repeat_smp), vec3(t, min(float(l), 21.0)));
    vec3 dp1 = dFdx(world_pos), dp2 = dFdy(world_pos);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    if (l < 16) {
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
            emit = vec3(1.0, 0.52, 0.18) * 1.1 * bounce.w * on;
        }
    }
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
    gl_Position = view_proj * vec4(pos, 1.0);
}
@end
@fs fs_mesh_shadow
void main() { }
@end
@program mesh_shadow vs_mesh_shadow fs_mesh_shadow
