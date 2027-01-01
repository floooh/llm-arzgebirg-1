// LLM maintained
// Developing the image: everything between the scene and the display.
@include ../common.glsl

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
@include_block hdr
layout(binding=0) uniform texture2D scene;
layout(binding=0) uniform sampler scene_smp;
layout(binding=0) uniform post_params {
    vec4 grade;         // x: white, y: contrast, z: saturation, w: warm light and cool shadows
    float fade;         // 1: black
};
in vec2 uv;
out vec4 frag_color;

// ACES approximation (Krzysztof Narkowicz), with a bit less contrast
vec3 curve(vec3 c) {
    return clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
}

vec3 tonemap(vec3 c) {
    // With one curve for each channel, a bright orange becomes yellow, because red can't get brighter but green can.
    // The second color keeps the hue, only very bright light becomes white.
    float peak = max(max(c.x, max(c.y, c.z)), 1e-4);
    float bright = 1.0 - exp(-1.55 * peak);
    vec3 same_hue = mix(c / peak, vec3(1.0), 1.0 - exp(-0.09 * peak)) * bright;
    c = mix(curve(c), same_hue, 0.7);
    c = pow(c, vec3(1.0 / 2.2));
    // like developing a photo: a real white, and an S-curve which keeps the details in dark forests. The curve also
    // makes the colors a bit stronger.
    c = min(c * grade.x, 1.0);
    return mix(c, c * c * (3.0 - 2.0 * c), grade.y * smoothstep(0.02, 0.35, c));
}

void main() {
    vec3 c = hdr_decode(texture(sampler2D(scene, scene_smp), uv).xyz);
    float l = dot(c, vec3(0.25, 0.65, 0.10));
    // the eye sees dark things less colorful and more blue, and sunlight is warm
    float bright = l / (l + 0.18);
    c *= mix(vec3(1.0), mix(vec3(0.96, 0.99, 1.06), vec3(1.02, 1.0, 0.96), bright), grade.w);
    c = max(mix(vec3(l), c, grade.z), 0.0);
    c = tonemap(c);
    frag_color = vec4(c * (1.0 - fade), 1.0);
}
@end
@program post vs_post fs_post
