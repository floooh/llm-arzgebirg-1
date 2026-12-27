// LLM maintained
@include ../render/common.glsl
@include rock.glsl

@vs vs_rocks
@glsl_options fixup_clipspace
@include_block vs_common
in vec3 pos;
in vec4 normal;
in vec2 texcoord;
in vec4 color0;
out vec3 world_pos;
out vec3 vnormal;
out vec2 info;          // x: height above the ground, y: ambient occlusion

void main() {
    world_pos = pos;
    vnormal = normal.xyz;
    info = vec2(texcoord.x, color0.x * 2.0);
    gl_Position = to_clip(pos);
}
@end

@fs fs_rocks
@include_block fs_common
@include_block fs_materials
@include_block fs_rock
in vec3 world_pos;
in vec3 vnormal;
in vec2 info;
out vec4 frag_color;

void main() {
    vec3 wp = world_pos;
    float dist = distance(wp, eye.xyz);
    vec3 n = normalize(vnormal);
    // the top: moss, grass and small stones
    surface s = sample_material(0.0, wp.xz * 0.4, 0.0);
    surface stone = sample_material(4.0, wp.xz * 0.31, 0.0);
    float patches = vnoise(wp.xz * 0.45) * 0.65 + vnoise(wp.xz * 1.9) * 0.35;
    s.color = mix(s.color * vec3(0.55, 0.62, 0.45), stone.color, smoothstep(0.42, 0.62, patches));
    s.bump = stone.bump;
    float side = 1.0 - smoothstep(0.72, 0.88, n.y);
    vec3 bump = vec3(s.bump.x, 0.0, s.bump.y) * (1.0 - side);
    if (side > 0.0) {
        bump += sample_rock(wp, n, rock_layer(wp), dist, s, side);
    }
    // wet and green next to the ground
    float low = 1.0 - smoothstep(0.0, 1.8, info.x + 1.2 * (patches - 0.5));
    s.color = mix(s.color, vec3(0.026, 0.034, 0.013), 0.6 * low);
    vec3 bumped = normalize(n + bump * (1.0 - 0.6 * smoothstep(100.0, 600.0, dist)));
    float ao = info.y * s.ao;
    float light = max(dot(bumped, sun_dir.xyz), 0.0) * sun_shadow(wp, n);
    frag_color = finish(s.color * (sun_color.xyz * light + ambient_light(bumped) * ao), wp);
}
@end
@program rocks vs_rocks fs_rocks
