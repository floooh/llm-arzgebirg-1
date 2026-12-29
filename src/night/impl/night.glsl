// LLM maintained
// They have their own light, and don't need the one of the world.
@include ../../render/common.glsl

@vs vs_figure_main
@glsl_options fixup_clipspace
@include_block vs_common
layout(binding=2) uniform vs_figure {
    vec4 origin;        // w: 1 is completely visible
    vec4 turn;          // cos and sin
};
in vec3 pos;
in vec4 normal;
in vec4 color0;
out vec3 local_pos;
out vec3 world_pos;
out vec3 vnormal;
out vec2 look;          // brightness, visibility
void main() {
    vec3 p = pos, n = normal.xyz;
    // the smock moves like smoke
    float loose = smoothstep(1.1, 0.0, p.y);
    p.xz += loose * 0.07 * vec2(sin(vs_eye.w * 1.3 + p.y * 5.0), cos(vs_eye.w * 1.7 + p.y * 4.0));
    local_pos = p;
    world_pos = origin.xyz + vec3(p.x * turn.x + p.z * turn.y, p.y, p.z * turn.x - p.x * turn.y);
    vnormal = vec3(n.x * turn.x + n.z * turn.y, n.y, n.z * turn.x - n.x * turn.y);
    look = vec2(color0.x * 2.0, origin.w);
    gl_Position = to_clip(world_pos);
}
@end

@fs fs_figure
@include_block fs_common
in vec3 local_pos;
in vec3 world_pos;
in vec3 vnormal;
in vec2 look;
out vec4 frag_color;
void main() {
    float t = eye.w;
    vec3 view = normalize(eye.xyz - world_pos);
    float rim = pow(1.0 - abs(dot(normalize(vnormal), view)), 1.6);
    vec2 p = vec2(local_pos.x + local_pos.z, local_pos.y);
    float smoke = vnoise(p * vec2(5.0, 3.0) - vec2(0.0, t * 0.5)) * 0.6;
    smoke += vnoise(p * vec2(13.0, 7.0) - vec2(t * 0.3, t)) * 0.4;
    // there are no feet
    float body = smoothstep(0.05, 0.95, local_pos.y + 0.35 * (smoke - 0.5));
    bool is_eye = look.x > 1.5;
    float alpha = is_eye ? 1.0 : (0.14 + 0.62 * rim) * smoothstep(0.10, 0.80, smoke + 0.12) * body;
    vec3 c = mix(vec3(0.16, 0.30, 0.42), vec3(0.62, 0.84, 0.95), clamp(rim * 1.2 * smoke + 0.1, 0.0, 1.0));
    // it dissolves in patches
    alpha *= smoothstep(smoke * 0.6, smoke * 0.6 + 0.4, look.y);
    frag_color = vec4(is_eye ? vec3(0.9, 1.0, 1.0) : c, clamp(alpha, 0.0, 1.0));
}
@end
@program figure vs_figure_main fs_figure

@vs vs_lamp_main
@glsl_options fixup_clipspace
@include_block vs_common
layout(binding=2) uniform vs_lamp {
    vec4 center;        // w: brightness
    vec4 cam_right;
    vec4 cam_up;
};
out vec2 at;            // meters
out float power;
void main() {
    vec2 q = vec2(gl_VertexIndex == 1 || gl_VertexIndex == 2 || gl_VertexIndex == 4,
        gl_VertexIndex == 2 || gl_VertexIndex == 4 || gl_VertexIndex == 5) * 2.0 - 1.0;
    at = q * 1.5;
    power = center.w;
    gl_Position = to_clip(center.xyz + cam_right.xyz * at.x + cam_up.xyz * at.y);
}
@end

@fs fs_lamp
@include_block fs_common
in vec2 at;
in float power;
out vec4 frag_color;
void main() {
    float t = eye.w;
    // the flame gets thin at the top
    vec2 p = at - vec2(0.02 * sin(t * 9.0 + at.y * 20.0) * smoothstep(0.0, 0.12, at.y), 0.0);
    float width = 0.028 * smoothstep(-0.05, 0.0, p.y) * (1.0 - smoothstep(0.0, 0.15, p.y));
    float flame = smoothstep(width, width * 0.3, abs(p.x)) * step(0.001, width);
    float r = length(at);
    float halo = 0.30 * exp(-r * 5.0) + 0.10 * exp(-r * 2.0);
    halo *= smoothstep(1.5, 0.7, r);
    vec3 c = vec3(1.0, 0.80, 0.42) * flame + vec3(1.0, 0.52, 0.18) * halo;
    frag_color = vec4(c * power, 1.0);
}
@end
@program lamp vs_lamp_main fs_lamp
