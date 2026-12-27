// LLM maintained
// Shared code for all shaders: camera, light, shadows, air.
// NOTE: the slots used here are reserved in all these shaders: uniform blocks 0 and 1, views 0 to 3, samplers 0 to 2
@ctype mat4 mat44_t
@ctype vec4 vec4_t
@ctype vec3 vec3_t

@block vs_common
layout(binding=0) uniform vs_frame {
    mat4 view_proj;     // without the position of the camera, see to_clip(). In the shadow pass: view of the light
    vec4 vs_eye;        // w: time in seconds
    vec4 wind;          // xy: direction, z: strength
};

// From world to clip space. The camera is subtracted first: world coordinates are up to 5000 m, a matrix with the
// position of the camera would round the depth to a few centimeters.
vec4 to_clip(vec3 world_pos) {
    return view_proj * vec4(world_pos - vs_eye.xyz, 1.0);
}

vec3 to_linear(vec3 srgb) {
    return pow(abs(srgb), vec3(2.2));
}

// moves plants in the wind, 'weight' is 0 at the ground
vec3 wind_offset(vec3 world_pos, float weight) {
    float t = vs_eye.w;
    float gust = 0.5 + 0.5 * sin(dot(world_pos.xz, wind.xy) * 0.045 - t * 0.9);
    float sway = sin(t * 1.7 + world_pos.x * 0.35 + world_pos.z * 0.27) + 0.5 * sin(t * 3.1 + world_pos.x * 1.3);
    vec2 d = wind.xy * wind.z * (0.35 + gust) * (0.6 + 0.35 * sway);
    return vec3(d.x, -0.15 * abs(sway) * wind.z, d.y) * weight;
}
@end

@block fs_common
layout(binding=1) uniform fs_frame {
    mat4 shadow_near;   // world space to texture coordinates
    mat4 shadow_far;
    vec4 eye;           // w: time in seconds
    vec4 sun_dir;       // xyz: direction to the sun, w: size of a shadow map texel (near)
    vec4 sun_color;     // w: exposure
    vec4 zenith;        // w: size of a shadow map texel (far)
    vec4 horizon;       // w: strength of the glow around the sun
    vec4 bounce;        // light from the ground, w: 1 in the evening and at night
    vec4 fog;           // x: density, y: 1 / height falloff, z: density of the mist in the valleys, w: its height
    vec4 shadow_range;  // x: distance where the far shadow map ends, y: cloud cover, zw: cloud movement
    vec4 grade;         // x: white, y: contrast, z: saturation, w: brightness of the ambient light
};
layout(binding=0) uniform texture2D shadow_map;
layout(binding=0) uniform sampler shadow_smp;
// far away shadows, R: only mountains, G: with trees
layout(binding=1) uniform texture2D sun_map;
layout(binding=1) uniform sampler clamp_smp;
// see clouds()
layout(binding=2) uniform texture2D cloud_map;
layout(binding=2) uniform sampler cloud_smp;

const float world_size = 10240.0;
const float cloud_period = 16.0;

vec3 to_lin(vec3 srgb) {
    return pow(abs(srgb), vec3(2.2));
}

float hash21(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i), b = hash21(i + vec2(1, 0)), c = hash21(i + vec2(0, 1)), d = hash21(i + vec2(1, 1));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// The same as vnoise(), but it repeats after 'cloud_period'.
float cloud_noise(vec2 p) {
    vec2 i = mod(floor(p), cloud_period), j = mod(i + 1.0, cloud_period), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(vec2(j.x, i.y)), f.x), mix(hash21(vec2(i.x, j.y)), hash21(j), f.x), f.y);
}

// How thick the clouds are. The sky calculates this, 'cloud_map' contains one period of it for the shadows.
float clouds(vec2 p) {
    float sum = 0.0, amp = 0.5;
    for (int i = 0; i < 4; i++) {
        sum += amp * cloud_noise(p);
        // rotated and about twice as fine, only whole numbers keep the period
        p = mat2(2.0, 1.0, -1.0, 2.0) * p + 7.3;
        amp *= 0.5;
    }
    return sum;
}

vec3 sky_color(vec3 d) {
    float h = max(d.y, 0.0);
    vec3 c = mix(horizon.xyz, zenith.xyz, 1.0 - exp(-h * 4.2));
    float s = max(dot(d, sun_dir.xyz), 0.0);
    c += sun_color.xyz * horizon.w * (0.10 * pow(s, 5.0) + 0.16 * pow(s, 40.0)) * exp(-h * 2.0);
    return c;
}

float sample_shadow(vec3 p, float bias, float radius) {
    float sum = 0.0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 uv = p.xy + vec2(float(x), float(y)) * radius * vec2(0.5, 1.0);
            sum += texture(sampler2DShadow(shadow_map, shadow_smp), vec3(uv, p.z - bias));
        }
    }
    return sum / 9.0;
}

float cloud_shadow(vec3 wp) {
    vec2 p = (wp.xz + sun_dir.xz / max(sun_dir.y, 0.15) * (900.0 - wp.y)) * 0.0011 + shadow_range.zw;
    float thick = texture(sampler2D(cloud_map, cloud_smp), p / cloud_period).x;
    float dark = 0.70 + 0.18 * shadow_range.y;
    return 1.0 - dark * smoothstep(0.62 - 0.3 * shadow_range.y, 0.75 - 0.2 * shadow_range.y, thick);
}

// Shadows of the mountains, without and with the forests. The texture has two maps: the world is at the top, and below
// are the surroundings with a lower resolution, see sunmap.c.
vec2 mountain_shadow(vec2 p) {
    vec2 uv = p / world_size + 0.5;
    // half a pixel less, so that the filter doesn't read the other map
    vec2 inner = clamp(uv, 0.5 / 1024.0, 1.0 - 0.5 / 1024.0) * vec2(1.0, 2.0 / 3.0);
    vec2 outer = clamp(p / (5.0 * world_size) + 0.5, 0.5 / 512.0, 1.0 - 0.5 / 512.0) / vec2(2.0, 3.0)
        + vec2(0.0, 2.0 / 3.0);
    bool outside = any(greaterThan(abs(uv - 0.5), vec2(0.5)));
    return textureLod(sampler2D(sun_map, clamp_smp), outside ? outer : inner, 0.0).xy;
}

// 0: dark, 1: in the sun
float sun_shadow(vec3 wp, vec3 n) {
    float dist = distance(wp, eye.xyz);
    vec2 baked = mountain_shadow(wp.xz);
    float res = cloud_shadow(wp);
    float fade = smoothstep(shadow_range.x * 0.75, shadow_range.x, dist);
    if (fade >= 1.0) {
        return res * baked.y;
    }
    vec3 p = (shadow_near * vec4(wp + n * 0.04, 1.0)).xyz;
    vec2 e = abs(p.xy * 2.0 - 1.0);
    float s;
    if (max(e.x, e.y) < 0.96) {
        s = sample_shadow(vec3(p.x * 0.5, p.yz), 0.0004, sun_dir.w);
    } else {
        p = (shadow_far * vec4(wp + n * 0.12, 1.0)).xyz;
        e = abs(p.xy * 2.0 - 1.0);
        s = max(e.x, e.y) < 0.98 ? sample_shadow(vec3(p.x * 0.5 + 0.5, p.yz), 0.0006, zenith.w) : 1.0;
    }
    return res * mix(s * baked.x, baked.y, fade);
}

vec3 ambient_light(vec3 n) {
    float up = n.y * 0.5 + 0.5;
    return mix(bounce.xyz, mix(horizon.xyz, zenith.xyz, 0.45) * 1.55, up) * grade.w;
}

// aerial perspective: the air scatters more of the blue light
vec3 apply_fog(vec3 c, vec3 wp) {
    vec3 v = wp - eye.xyz;
    float dist = length(v);
    vec3 d = v / max(dist, 0.001);
    float k = v.y * fog.y;
    float od = fog.x * dist * exp(-eye.y * fog.y) * (abs(k) > 0.001 ? (1.0 - exp(-k)) / k : 1.0);
    vec3 t = exp(-od * vec3(0.62, 0.85, 1.25));
    vec3 air = sky_color(normalize(vec3(d.x, max(d.y, 0.0) * 0.6 + 0.015, d.z)));
    c = c * t + air * (1.0 - t);
    float mist = fog.z * (1.0 - exp(-dist * 0.0012)) * smoothstep(fog.w, fog.w * 0.25, wp.y);
    return mix(c, air * 1.05, mist);
}

vec3 tonemap(vec3 c) {
    c *= sun_color.w;
    // ACES approximation (Krzysztof Narkowicz), with a bit less contrast
    c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
    // like developing a photo: a real white, and an S-curve which keeps the details in dark forests. The curve also
    // makes the colors a bit stronger.
    c = min(c * grade.x, 1.0);
    c = mix(c, c * c * (3.0 - 2.0 * c), grade.y * smoothstep(0.02, 0.35, c));
    return clamp(mix(vec3(dot(c, vec3(0.3, 0.6, 0.1))), c, grade.z), 0.0, 1.0);
}

vec4 finish(vec3 c, vec3 wp) {
    return vec4(tonemap(apply_fog(c, wp)), 1.0);
}
@end

@block fs_materials
layout(binding=3) uniform texture2DArray material_color;    // A: height
layout(binding=4) uniform texture2DArray material_normal;   // XY: normal, Z: ambient occlusion, W: roughness
layout(binding=3) uniform sampler repeat_smp;
@end
