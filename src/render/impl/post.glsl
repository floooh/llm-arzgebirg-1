// LLM maintained
// Glow of bright light, and developing the image: everything between the scene and the display.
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

//=== glow: half the size each time, and then all of them are added again ======
@block fs_bloom_common
@include_block hdr
layout(binding=0) uniform texture2D source;
layout(binding=0) uniform sampler source_smp;
layout(binding=0) uniform bloom_params {
    vec4 texel;         // xy: size of a pixel in 'source', z: how much of the smaller image
};
in vec2 uv;
out vec4 frag_color;

vec3 tap(float x, float y) {
    return hdr_decode(texture(sampler2D(source, source_smp), uv + vec2(x, y) * texel.xy).xyz);
}
@end

@fs fs_bloom_down
@include_block fs_bloom_common
void main() {
    // a wide filter, otherwise small bright things flicker
    vec3 c = 0.25 * tap(0.0, 0.0);
    c += 0.125 * (tap(-1.0, -1.0) + tap(1.0, -1.0) + tap(-1.0, 1.0) + tap(1.0, 1.0));
    c += 0.0625 * (tap(-2.0, 0.0) + tap(2.0, 0.0) + tap(0.0, -2.0) + tap(0.0, 2.0));
    frag_color = vec4(hdr_encode(c), 1.0);
}
@end
@program bloom_down vs_post fs_bloom_down

@fs fs_bloom_up
@include_block fs_bloom_common
layout(binding=1) uniform texture2D larger;
void main() {
    vec3 c = 0.25 * tap(0.0, 0.0);
    c += 0.125 * (tap(-1.0, 0.0) + tap(1.0, 0.0) + tap(0.0, -1.0) + tap(0.0, 1.0));
    c += 0.0625 * (tap(-1.0, -1.0) + tap(1.0, -1.0) + tap(-1.0, 1.0) + tap(1.0, 1.0));
    vec3 own = hdr_decode(texture(sampler2D(larger, source_smp), uv).xyz);
    frag_color = vec4(hdr_encode(mix(own, c, texel.z)), 1.0);
}
@end
@program bloom_up vs_post fs_bloom_up

//=== the final image ==========================================================
@fs fs_post
@include_block hdr
layout(binding=0) uniform texture2D scene;
layout(binding=1) uniform texture2D bloom;
layout(binding=0) uniform sampler scene_smp;
layout(binding=0) uniform post_params {
    vec4 params;        // xy: size of a pixel, z: sharpening, w: 1 is a fade to black
    vec4 grade;         // x: white, y: contrast, z: saturation, w: warm light and cool shadows
    vec4 border;        // x: how much darker the corners are, y: strength of the glow
};
in vec2 uv;
out vec4 frag_color;

vec3 load(vec2 offset) {
    return texture(sampler2D(scene, scene_smp), uv + params.xy * offset).xyz;
}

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
    vec3 c = load(vec2(0.0));
    vec3 blur = load(vec2(0.8, 0.3)) + load(vec2(-0.8, -0.3)) + load(vec2(-0.3, 0.8)) + load(vec2(0.3, -0.8));
    // not at the edges of very bright things, this would look like an outline
    float sharp = params.z * smoothstep(0.85, 0.65, max(c.x, max(c.y, c.z)));
    c = hdr_decode(clamp(c + (c - blur * 0.25) * sharp, 0.0, 1.0));
    if (border.y > 0.0) {
        c = mix(c, hdr_decode(texture(sampler2D(bloom, scene_smp), uv).xyz), border.y);
    }
    // Like on a photo, the corners get less light. This is different from black corners: the colors stay clear.
    vec2 q = uv - 0.5;
    c *= 1.0 - border.x * smoothstep(0.25, 0.85, length(q));
    float l = dot(c, vec3(0.25, 0.65, 0.10));
    // the eye sees dark things less colorful and more blue, and sunlight is warm
    float bright = l / (l + 0.18);
    c *= mix(vec3(1.0), mix(vec3(0.88, 0.98, 1.18), vec3(1.06, 1.0, 0.90), bright), grade.w);
    c = max(mix(vec3(l), c, grade.z), 0.0);
    c = tonemap(c);
    frag_color = vec4(c * (1.0 - params.w), 1.0);
}
@end
@program post vs_post fs_post
