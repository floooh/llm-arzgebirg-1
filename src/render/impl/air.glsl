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
    // the camera of the last frame, right and down are divided by the size of the image
    vec4 last_eye;      // w: how much of the last frame is used
    vec4 last_right;
    vec4 last_down;
    vec4 last_fwd;
    vec4 shift;         // xyz: changes in each frame, 0 to 1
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

// How much light arrives in each slice. The cells are much larger than branches, and only a few points of them are
// looked up. So they are other points in each frame, blended with the result of the last frames at the same place.
// Otherwise the light flickers when the camera moves.
@fs fs_air_light
@include_block fs_common
@include_block fs_air_common
layout(binding=5) uniform texture2D last_light;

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

float last_slice(float i, vec2 uv) {
    vec2 tile = vec2(mod(i, AIR_COLUMNS), floor(i / AIR_COLUMNS));
    return textureLod(sampler2D(last_light, clamp_smp), (tile + uv) / vec2(AIR_COLUMNS, air_grid.w), 0.0).x;
}

// the light at the same place in the last frame, -1 if it wasn't visible
float light_before(vec3 p) {
    vec3 v = p - last_eye.xyz;
    float z = dot(v, last_fwd.xyz), dist = length(v);
    vec2 uv = vec2(dot(v, last_right.xyz), dot(v, last_down.xyz)) / max(z, 0.001) * 0.5 + 0.5;
    float t = log(dist / 8.0 + 1.0) / 8.1 * air_grid.z - 0.5;
    if (z <= 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || t > air_grid.z - 1.0) {
        return -1.0;
    }
    uv = clamp(uv, 0.5 / air_grid.xy, 1.0 - 0.5 / air_grid.xy);
    t = max(t, 0.0);
    float i = min(floor(t), air_grid.z - 2.0);
    return mix(last_slice(i, uv), last_slice(i + 1.0, uv), t - i);
}

void main() {
    vec3 pos = position();
    vec3 d = ray(pos.yz + (shift.xy - 0.5) / air_grid.xy);
    float from_dist = air_distance(pos.x / air_grid.z), to = air_distance((pos.x + 1.0) / air_grid.z);
    float sum = 0.0, num = from_dist < shadow_range.x * 1.3 ? 4.0 : 2.0;
    // a different start for neighbors hides the steps
    float start = fract(dot(floor(gl_FragCoord.xy), vec2(0.5, 0.25)) + shift.z);
    for (float i = 0.0; i < num; i++) {
        // the fog is smooth, it doesn't need this
        float fog_light = fog_shadow(eye.y + d.y * mix(from_dist, to, (i + 0.5) / num));
        sum += fog_light * light_at(eye.xyz + d * mix(from_dist, to, (i + start) / num));
    }
    float light = sum / num;
    if (last_eye.w > 0.0) {
        float last = light_before(eye.xyz + ray(pos.yz) * air_distance((pos.x + 0.5) / air_grid.z));
        light = last >= 0.0 ? mix(light, last, last_eye.w) : light;
    }
    frag_color = vec4(light, 0.0, 0.0, 1.0);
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
    float from_dist = 0.0, sum = 0.0, total = 0.0, through = 1.0, ray_light = 0.0;
    for (float i = 0.0; i <= pos.x; i++) {
        float to = air_distance((i + 1.0) / air_grid.z), size = to - from_dist;
        float height = eye.y + d.y * (from_dist + 0.5 * size);
        float density = haze.x * exp(-height * haze.y);
        density += haze.z * 0.0012 * smoothstep(haze.w, haze.w * 0.25, height);
        density += fog.x / (1.0 + exp((height - fog.y) * fog.z));
        float after = through * exp(-density * size);
        ivec2 tile = ivec2(int(i) % int(AIR_COLUMNS), int(i) / int(AIR_COLUMNS));
        float light = texelFetch(sampler2D(light_map, light_smp), tile * ivec2(air_grid.xy) + pixel, 0).x;
        sum += light * (through - after);
        total += through - after;
        // only close to the camera, further away there are so many rays that they'd be an even glow
        ray_light += light * through * (exp(-from_dist * rays.x) - exp(-to * rays.x));
        through = after;
        from_dist = to;
    }
    frag_color = vec4(sum / max(total, 1e-6), ray_light, 0.0, 1.0);
}
@end
@program air_sum vs_air fs_air_sum
