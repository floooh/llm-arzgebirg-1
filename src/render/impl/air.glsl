// LLM maintained
// Sunlight and shadows in the air. The space in front of the camera is divided into slices, all of them are next to
// each other in one texture. See air_light() in common.glsl.
@include ../common.glsl

@vs vs_air
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
@end

@block fs_air_common
layout(binding=2) uniform air_params {
    vec4 ray_right;     // from the center of the image to the border
    vec4 ray_down;      // in the direction of gl_FragCoord.y
    vec4 ray_fwd;
};
out vec4 frag_color;

// x: slice, yz: position in the image, 0 to 1
vec3 position(void) {
    vec2 tile = floor(gl_FragCoord.xy / air_grid.xy);
    return vec3(tile.x + tile.y * AIR_COLUMNS, gl_FragCoord.xy / air_grid.xy - tile);
}

vec3 ray(vec2 uv) {
    vec2 p = uv * 2.0 - 1.0;
    return normalize(ray_fwd.xyz + ray_right.xyz * p.x + ray_down.xyz * p.y);
}
@end

// how much light arrives in each slice
@fs fs_air_light
@include_block fs_common
@include_block fs_air_common

float light_at(vec3 p) {
    float height = air_shadow_height(p.xz);
    float lit = smoothstep(-6.0, 22.0, p.y - height);
    vec3 s = (shadow_far * vec4(p, 1.0)).xyz;
    vec2 e = abs(s.xy * 2.0 - 1.0);
    if (max(e.x, e.y) < 0.98) {
        // between trees
        vec3 q = vec3(s.x * 0.5 + 0.5, s.yz);
        float near = textureLod(sampler2DShadow(shadow_map, shadow_smp), q, 0.0);
        lit = mix(near, lit * near, smoothstep(0.7, 0.98, max(e.x, e.y)));
    }
    return lit * cloud_shadow(p);
}

void main() {
    vec3 pos = position();
    vec3 d = ray(pos.yz);
    float from_dist = air_distance(pos.x / air_grid.z), to = air_distance((pos.x + 1.0) / air_grid.z);
    float sum = 0.0, num = from_dist < shadow_range.x * 1.3 ? 8.0 : 3.0;
    // a different start for neighbors hides the steps
    float start = fract(dot(floor(gl_FragCoord.xy), vec2(0.5, 0.25)) + 0.125);
    for (float i = 0.0; i < num; i++) {
        sum += light_at(eye.xyz + d * mix(from_dist, to, (i + start) / num));
    }
    frag_color = vec4(sum / num, 0.0, 0.0, 1.0);
}
@end
@program air_light vs_air fs_air_light

// the sum of all slices in front
@fs fs_air_sum
@include_block fs_common
@include_block fs_air_common
layout(binding=0) uniform texture2D light_map;
layout(binding=0) uniform sampler light_smp;

void main() {
    vec3 pos = position();
    vec3 d = ray(pos.yz);
    ivec2 pixel = ivec2(floor(pos.yz * air_grid.xy));
    float from_dist = 0.0, sum = 0.0, total = 0.0, through = 1.0;
    for (float i = 0.0; i <= pos.x; i++) {
        float to = air_distance((i + 1.0) / air_grid.z), size = to - from_dist;
        float height = eye.y + d.y * (from_dist + 0.5 * size);
        float density = fog.x * exp(-height * fog.y) + fog.z * 0.0012 * smoothstep(fog.w, fog.w * 0.25, height);
        float after = through * exp(-density * size);
        ivec2 tile = ivec2(int(i) % int(AIR_COLUMNS), int(i) / int(AIR_COLUMNS));
        float light = texelFetch(sampler2D(light_map, light_smp), tile * ivec2(air_grid.xy) + pixel, 0).x;
        sum += light * (through - after);
        total += through - after;
        through = after;
        from_dist = to;
    }
    frag_color = vec4(sum / max(total, 1e-6), 0.0, 0.0, 1.0);
}
@end
@program air_sum vs_air fs_air_sum
