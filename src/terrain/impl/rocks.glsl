// LLM maintained
@include ../../render/common.glsl
@include rock.glsl

@block rocks_vertex
#define NO_NORMAL
@include_block vs_common
@include_block vs_object
VARYING vec3 world_pos;
VARYING vec3 view_pos;      // relative to the camera
VARYING vec3 info;          // x: height above the ground, y: ambient occlusion, z: brightness of basalt, or 0

void main() {
    load_vertex();
    world_pos = pos;
    view_pos = pos - vs_eye.xyz;
    info = vec3(texcoord.x, color0.x * 2.0, texcoord.y);
    gl_Position = to_clip(pos);
}
@end
@vs vs_rocks
@glsl_options fixup_clipspace
@include_block rocks_vertex
@end
@vs vs_rocks_debug
@glsl_options fixup_clipspace
#define DEBUG_VIEW
@include_block rocks_vertex
@end

@fs fs_rocks
@include_block fs_common
@include_block fs_materials
@include_block fs_soil
@include_block fs_rock
in vec3 world_pos;
in vec3 view_pos;
in vec3 info;
out vec4 frag_color;

// Columns: grey, with lighter stains which run down, and cracks across. Grass and earth on the top.
vec3 sample_basalt(vec3 wp, vec3 n, float shade, float dist, inout surface s, float side) {
    // the sides are flat, so there's a direction along each of them
    vec2 along = vec2(-n.z, n.x) / max(length(n.xz), 0.001);
    vec2 uv = vec2(dot(wp.xz, along), wp.y);
    surface a = sample_material(4.0, uv * vec2(0.42, 0.17) + shade * 7.0, 0.0);
    float light = dot(a.color, vec3(0.3, 0.6, 0.1));
    float stains = vnoise(vec2(uv.x * 1.7 + shade * 31.0, uv.y * 0.11));
    // some columns are more brown than others
    vec3 c = mix(vec3(0.070, 0.070, 0.074), vec3(0.19, 0.185, 0.17), shade);
    c = mix(c, c * vec3(1.10, 0.95, 0.82), smoothstep(0.5, 0.9, fract(shade * 13.0)));
    c = mix(c, vec3(0.25, 0.24, 0.205), 0.5 * smoothstep(0.55, 0.85, stains));
    c *= 0.45 + 5.0 * light;
    // each column has its own cracks
    float y = wp.y * 0.15 + shade * 57.0 + 0.06 * vnoise(uv * 2.0);
    float crack = abs(fract(y) - 0.5) / 0.15;
    float near = 1.0 - smoothstep(60.0, 220.0, dist);
    c *= 1.0 - 0.5 * near * (1.0 - smoothstep(0.015, 0.05, crack));
    s = surface(mix(s.color * vec3(1.7, 1.45, 1.1), c, side), a.bump * side, mix(1.0, a.ao, side), a.height);
    return 0.8 * side * vec3(along.x * a.bump.x, a.bump.y, along.y * a.bump.x);
}

// Rock breaks with sharp edges, so all triangles are flat. The normal isn't in the mesh, this way they can share their
// vertices.
vec3 flat_normal() {
    vec3 n = normalize(cross(dFdx(view_pos), dFdy(view_pos)));
    // y goes down in some backends
    return dot(n, view_pos) > 0.0 ? -n : n;
}

void main() {
    vec3 wp = world_pos;
    float dist = distance(wp, eye.xyz);
    vec3 n = flat_normal();
    // the top: moss, grass and small stones
    surface s = sample_material(0.0, wp.xz * 0.4, 0.0);
    surface stone = sample_material(4.0, wp.xz * 0.31, 0.0);
    float patches = vnoise(wp.xz * 0.45) * 0.65 + vnoise(wp.xz * 1.9) * 0.35;
    s.color = mix(s.color * vec3(0.55, 0.62, 0.45), stone.color, smoothstep(0.42, 0.62, patches));
    s.bump = stone.bump;
    float side = 1.0 - smoothstep(0.72, 0.88, n.y);
    vec3 bump = vec3(s.bump.x, 0.0, s.bump.y) * (1.0 - side);
    if (info.z > 0.0) {
        bump = sample_basalt(wp, n, info.z, dist, s, side);
    } else if (side > 0.0) {
        bump += sample_rock(wp, n, rock_layer(wp), dist, s, side);
    }
    // wet and green next to the ground, but some of the rock is bare, otherwise low slabs would be completely green
    float low = 1.0 - smoothstep(0.0, 1.8, info.x + 1.2 * (patches - 0.5));
    low *= smoothstep(0.30, 0.55, vnoise(wp.xz * 0.7 + wp.y * 0.9 + 31.0));
    s.color = mix(s.color, vec3(0.026, 0.034, 0.013), 0.6 * low);
    vec3 bumped = normalize(n + bump * (1.0 - 0.6 * smoothstep(100.0, 600.0, dist)));
    float ao = info.y * s.ao;
    if (info.z == 0.0) {
        // less light below an overhang
        ao *= 1.0 - 0.45 * clamp(-n.y * 1.5, 0.0, 1.0);
    }
    blend_soil(wp, s.color, bumped, ao);
    float light = max(dot(bumped, sun_dir.xyz), 0.0) * sun_shadow(wp, n);
    frag_color = finish(s.color * (sun_color.xyz * light + ambient_light(bumped) * ao), wp);
}
@end
@program rocks vs_rocks fs_rocks

//=== debug view ===============================================================
@fs fs_debug
@include_block fs_common
@include_block fs_debug_view
@end
@program rocks_debug vs_rocks_debug fs_debug
