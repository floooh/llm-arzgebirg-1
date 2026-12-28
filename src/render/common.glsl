// LLM maintained
// Shared code for all shaders: camera, light, shadows, air.
// NOTE: the slots used here are reserved in all these shaders: uniform blocks 0 and 1, views 0 to 4 and 13 to 15,
// samplers 0 to 3. With fs_soil also views 11 and 12, and sampler 6
@ctype mat4 mat44_t
@ctype vec4 vec4_t
@ctype vec3 vec3_t

@block vs_common
layout(binding=0) uniform vs_frame {
    mat4 view_proj;     // without the position of the camera, see to_clip(). In the shadow pass: view of the light
    vec4 vs_eye;        // w: time in seconds
    vec4 wind;          // xy: direction, z: strength
};

// How high the terrain is raised in fields of grain, from the ground to the top. Relative to the range of the plants.
#define CROP_LOW (0.35)
#define CROP_FULL (0.70)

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

// The scene is stored in a texture with 10 bits per channel. Bright light has no limit, and the curve is similar to
// the one of the eye, so that filters and antialiasing also work with these values.
@block hdr
vec3 hdr_encode(vec3 c) {
    c = max(c, 0.0);
    return sqrt(c / (1.0 + c));
}

vec3 hdr_decode(vec3 c) {
    c = min(c * c, 0.996);
    return c / (1.0 - c);
}
@end

@block cloud_common
const float CLOUD_PERIOD = 16.0;        // of the cloud map
const float CLOUD_SCALE = 0.0006;       // from meters to the cloud map
const float CLOUD_BASE = 1500.0;        // height of the clouds, from the lowest point of the world
const float CLOUD_TOP = 2350.0;
const float EARTH_RADIUS = 6371000.0;

// The cloud map is used twice: the second one is much larger, for groups of clouds and gaps between them.
float cloud_thick(float cells, float groups) {
    return cells + (groups - 0.47) * 0.75;
}
const float CLOUD_GROUPS = 0.17;

// 'thick' is from cloud_thick(), 'amount' is the weather
float cloud_cover(float thick, float amount) {
    return smoothstep(0.77 - 0.42 * amount, 0.90 - 0.42 * amount, thick);
}

// the same for clouds with volume, higher values are higher clouds
float cloud_body(float thick, float amount) {
    return clamp((thick - 0.74 + 0.42 * amount) / 0.30, 0.0, 1.0);
}

// Direction and texture coordinates for the picture of the sky: an octahedron from above, with more pixels at the
// horizon.
vec3 dome_direction(vec2 uv) {
    vec2 q = uv * 2.0 - 1.0;
    vec2 p = vec2(q.x + q.y, q.x - q.y) * 0.5;
    float r = abs(p.x) + abs(p.y);
    float up = pow(max(1.0 - r, 0.0), 1.4);
    vec2 side = p / max(r, 1e-5) * (1.0 - up);
    return normalize(vec3(side.x, up + 1e-4, side.y));
}

vec2 dome_uv(vec3 d) {
    float up = max(d.y, 0.0) / (abs(d.x) + max(d.y, 0.0) + abs(d.z));
    vec2 p = d.xz / max(abs(d.x) + abs(d.z), 1e-5) * (1.0 - pow(up, 1.0 / 1.4));
    return vec2(p.x + p.y, p.x - p.y) * 0.5 + 0.5;
}
@end

@block fs_common
@include_block hdr
@include_block cloud_common
layout(binding=1) uniform fs_frame {
    mat4 shadow_near;   // world space to texture coordinates
    mat4 shadow_far;
    mat4 shadow_wide;
    vec4 wide_center;   // of the wide shadow map, w: radius
    vec4 eye;           // w: time in seconds
    vec4 sun_dir;       // xyz: direction to the sun, w: size of a shadow map texel (near)
    vec4 sun_color;     // w: exposure
    vec4 ambient;       // see atmosphere_t, w: 1 in the evening and at night
    vec4 ambient_x;     // w: size of a shadow map texel (far)
    vec4 ambient_y;     // w: brightness of the ambient light
    vec4 ambient_z;     // w: strength of the light in the haze around the sun
    vec4 sky_axis;      // xy: horizontal direction to the sun
    vec4 air;           // color of the air in the shadow
    vec4 air_grid;      // xy: size of a slice in pixels, z: number of slices, w: their number of rows
    vec4 screen;        // xy: size of a pixel
    // the two pictures of the sky, see clouds.h
    vec4 cloud_a;       // xyz: from the eye in the picture to the eye now, w: how much of the second picture
    vec4 cloud_b;
    vec4 fog;           // x: density, y: 1 / height falloff, z: density of the mist in the valleys, w: its height
    vec4 shadow_range;  // x: distance where the far shadow map ends, y: cloud cover, zw: cloud movement
    vec4 soil_area;     // xz: center of the maps in fs_soil, y: height where the depth is 0, w: radius
};
layout(binding=0) uniform texture2D shadow_map;
layout(binding=0) uniform sampler shadow_smp;
layout(binding=13) uniform texture2D shadow_wide_map;
// far away shadows, R: only mountains, G: with trees
layout(binding=1) uniform texture2D sun_map;
layout(binding=1) uniform sampler clamp_smp;
// how thick the clouds are, see clouds.glsl
layout(binding=2) uniform texture2D cloud_map;
layout(binding=2) uniform sampler cloud_smp;

// see atmosphere.h
layout(binding=14) uniform texture2D sky_map;

// see air_light()
layout(binding=15) uniform texture2D air_map;

const float world_size = 10240.0;
const float SOIL_SIZE = 1024.0;     // the same as in render.c
const float SOIL_RANGE = 120.0;
const float AIR_COLUMNS = 8.0;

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

vec3 sky_color(vec3 d) {
    float side = dot(d.xz, sky_axis.xy) / max(length(d.xz), 0.0001);
    vec2 uv = vec2(sqrt(sqrt(max(0.5 - 0.5 * side, 0.0))), sqrt(max(d.y, 0.0)));
    return textureLod(sampler2D(sky_map, clamp_smp), uv, 0.0).xyz;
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
    vec2 p = wp.xz + sun_dir.xz / max(sun_dir.y, 0.15) * (CLOUD_BASE + 150.0 - wp.y);
    vec2 uv = (p * CLOUD_SCALE + shadow_range.zw) / CLOUD_PERIOD;
    float thick = cloud_thick(texture(sampler2D(cloud_map, cloud_smp), uv).x,
                              texture(sampler2D(cloud_map, cloud_smp), uv * CLOUD_GROUPS).x);
    return 1.0 - (0.62 + 0.24 * shadow_range.y) * cloud_cover(thick, shadow_range.y);
}

// Shadows of the mountains. x: without forests, y: with them, z: height of the shadow with them. The texture has two
// maps: the world is at the top, and below are the surroundings with a lower resolution, see sunmap.c.
vec3 mountain_shadow(vec2 p) {
    vec2 uv = p / world_size + 0.5;
    // half a pixel less, so that the filter doesn't read the other map
    vec2 inner = clamp(uv, 0.5 / 1024.0, 1.0 - 0.5 / 1024.0) * vec2(1.0, 2.0 / 3.0);
    vec2 outer = clamp(p / (5.0 * world_size) + 0.5, 0.5 / 512.0, 1.0 - 0.5 / 512.0) / vec2(2.0, 3.0)
        + vec2(0.0, 2.0 / 3.0);
    bool outside = any(greaterThan(abs(uv - 0.5), vec2(0.5)));
    return textureLod(sampler2D(sun_map, clamp_smp), outside ? outer : inner, 0.0).xyz;
}

float air_shadow_height(vec2 p) {
    return mountain_shadow(p).z * 1020.0;
}

// Trees and houses which are too far away for the other shadow maps. x: 0 in the shadow, y: 1 where the map ends
vec2 wide_shadow(vec3 wp, vec3 n) {
    float end = smoothstep(wide_center.w * 0.75, wide_center.w * 0.93, distance(wp.xz, wide_center.xz));
    vec3 p = (shadow_wide * vec4(wp + n * 0.6, 1.0)).xyz;
    vec2 e = abs(p.xy * 2.0 - 1.0);
    end = max(end, smoothstep(0.94, 0.99, max(e.x, e.y)));
    if (end >= 1.0) {
        return vec2(1.0);
    }
    // two pixels are enough, each one is already filtered
    vec2 d = vec2(0.6, 0.4) / 2048.0;
    float a = textureLod(sampler2DShadow(shadow_wide_map, shadow_smp), vec3(p.xy + d, p.z), 0.0);
    float b = textureLod(sampler2DShadow(shadow_wide_map, shadow_smp), vec3(p.xy - d, p.z), 0.0);
    return vec2(0.5 * (a + b), end);
}

// 0: dark, 1: in the sun
float sun_shadow(vec3 wp, vec3 n) {
    float dist = distance(wp, eye.xyz);
    vec3 baked = mountain_shadow(wp.xz);
    float res = cloud_shadow(wp);
    float fade = smoothstep(shadow_range.x * 0.75, shadow_range.x, dist);
    float far = 1.0;
    if (fade > 0.0) {
        vec2 wide = wide_shadow(wp, n);
        far = mix(wide.x * baked.x, baked.y, wide.y);
        if (fade >= 1.0) {
            return res * far;
        }
    }
    vec3 p = (shadow_near * vec4(wp + n * 0.04, 1.0)).xyz;
    vec2 e = abs(p.xy * 2.0 - 1.0);
    float s;
    if (max(e.x, e.y) < 0.96) {
        s = sample_shadow(vec3(p.x * 0.5, p.yz), 0.0004, sun_dir.w);
    } else {
        p = (shadow_far * vec4(wp + n * 0.12, 1.0)).xyz;
        e = abs(p.xy * 2.0 - 1.0);
        s = max(e.x, e.y) < 0.98 ? sample_shadow(vec3(p.x * 0.5 + 0.5, p.yz), 0.0006, ambient_x.w) : 1.0;
    }
    return res * mix(s * baked.x, far, fade);
}

vec3 ambient_light(vec3 n) {
    vec3 c = ambient.xyz + ambient_x.xyz * n.x + ambient_y.xyz * n.y + ambient_z.xyz * n.z;
    return max(c, 0.0) * ambient_y.w;
}

// distance of the slices, t: 0 to 1
float air_distance(float t) {
    return 8.0 * (exp(t * 8.1) - 1.0);
}

// How much of the air between the eye and this pixel is in the sun. See air.glsl.
float air_light(float dist) {
    vec2 uv = clamp(gl_FragCoord.xy * screen.xy, 0.5 / air_grid.xy, 1.0 - 0.5 / air_grid.xy);
    // each slice contains the sum at its end
    float t = clamp(log(dist / 8.0 + 1.0) / 8.1 * air_grid.z - 1.0, 0.0, air_grid.z - 1.001);
    float i = floor(t), j = i + 1.0;
    vec2 scale = 1.0 / vec2(AIR_COLUMNS, air_grid.w);
    vec2 a = (vec2(mod(i, AIR_COLUMNS), floor(i / AIR_COLUMNS)) + uv) * scale;
    vec2 b = (vec2(mod(j, AIR_COLUMNS), floor(j / AIR_COLUMNS)) + uv) * scale;
    return mix(textureLod(sampler2D(air_map, clamp_smp), a, 0.0).x,
               textureLod(sampler2D(air_map, clamp_smp), b, 0.0).x, t - i);
}

// aerial perspective: the air scatters more of the blue light
vec3 apply_fog(vec3 c, vec3 wp) {
    vec3 v = wp - eye.xyz;
    float dist = length(v);
    vec3 d = v / max(dist, 0.001);
    float k = v.y * fog.y;
    float od = fog.x * dist * exp(-eye.y * fog.y) * (abs(k) > 0.001 ? (1.0 - exp(-k)) / k : 1.0);
    vec3 t = exp(-od * vec3(0.62, 0.85, 1.25));
    vec3 lit = sky_color(normalize(vec3(d.x, max(d.y, 0.0) * 0.6 + 0.015, d.z)));
    vec3 color = mix(air.xyz, lit, air_light(dist));
    c = c * t + color * (1.0 - t);
    float mist = fog.z * (1.0 - exp(-dist * 0.0012)) * smoothstep(fog.w, fog.w * 0.25, wp.y);
    return mix(c, color * 1.05, mist);
}

// all colors of the scene end here
vec4 finish(vec3 c, vec3 wp) {
    return vec4(hdr_encode(apply_fog(c, wp) * sun_color.w), 1.0);
}
@end

// the sky with the clouds, only for shaders which don't use the material textures
@block fs_clouds
layout(binding=3) uniform texture2D cloud_dome_a;
layout(binding=4) uniform texture2D cloud_dome_b;

// w: how much light from behind the clouds is visible, from the same place in the pictures as the clouds. Otherwise the
// stars disappear behind clouds which are somewhere else.
vec4 sky_with_clouds(vec3 d) {
    vec3 c = sky_color(d);
    float up = max(d.y, 0.0);
    // thin clouds of ice, far above the others
    vec2 p = (eye.xz * 0.0001 + d.xz / (up + 0.12) * 0.55) * mat2(0.8, 0.6, -0.6, 0.8);
    float ice = texture(sampler2D(cloud_map, cloud_smp), p * vec2(0.17, 0.36) + shadow_range.zw * 0.02).x;
    ice *= texture(sampler2D(cloud_map, cloud_smp), p * vec2(0.8, 1.5) + ice * 0.25).x;
    ice = smoothstep(0.16, 0.50, ice) * smoothstep(0.02, 0.25, up) * 0.24;
    float s = max(dot(d, sun_dir.xyz), 0.0);
    c = mix(c, sun_color.xyz * (0.20 + 0.35 * pow(s, 24.0)) + air.xyz * 0.6, ice);
    // Where the ray hits the clouds, and where this point is in the pictures: the camera and the clouds have moved.
    float b = EARTH_RADIUS * up;
    float dist = -b + sqrt(b * b + 2.0 * EARTH_RADIUS * max(CLOUD_BASE + 200.0 - eye.y, 50.0));
    vec3 da = normalize(d * dist + cloud_a.xyz), db = normalize(d * dist + cloud_b.xyz);
    vec3 v = mix(textureLod(sampler2D(cloud_dome_a, clamp_smp), dome_uv(da), 0.0).xyz,
                 textureLod(sampler2D(cloud_dome_b, clamp_smp), dome_uv(db), 0.0).xyz, cloud_a.w);
    // The pictures end at the height of the eye, but from a mountain the horizon is lower. The last row would be visible
    // as vertical lines, so the clouds disappear in the haze before that.
    v = mix(vec3(0.0, 0.0, 1.0), v, smoothstep(0.002, 0.028, d.y));
    // from above, there's more light from the sky
    vec3 cloud = sun_color.xyz * hdr_decode(vec3(v.x)).x
        + mix(air.xyz, vec3(dot(air.xyz, vec3(0.25, 0.65, 0.10))), 0.5) * v.y * 0.8;
    // the same haze as everywhere
    vec3 haze = exp(-dist * vec3(0.62, 0.85, 1.25) * 0.000022);
    return vec4(c * v.z + mix(c * (1.0 - v.z), cloud, haze), v.z);
}
@end

// Hides the hard edge where houses and trees stand in the ground. The maps show the ground around the camera from
// above.
@block fs_soil
@image_sample_type soil_depth unfilterable_float
layout(binding=11) uniform texture2D soil_color;            // W: ambient occlusion
layout(binding=12) uniform texture2D soil_depth;
@sampler_type soil_smp nonfiltering
layout(binding=6) uniform sampler soil_smp;

float soil_height(ivec2 p) {
    return soil_area.y - 2.0 * SOIL_RANGE * texelFetch(sampler2D(soil_depth, soil_smp), p, 0).x;
}

// Mixes the color and the normal with the ones of the ground, if it's only a few centimeters below.
void blend_soil(vec3 wp, inout vec3 color, inout vec3 n, inout float ao) {
    vec2 p = (wp.xz - soil_area.xz) / soil_area.w;
    float end = 1.0 - smoothstep(0.70, 0.85, length(p));
    if (end <= 0.0) {
        return;
    }
    vec2 uv = p * 0.5 + 0.5, texel = uv * SOIL_SIZE - 0.5, f = fract(texel);
    ivec2 i = ivec2(texel);
    float a = soil_height(i);
    // nearly all pixels end here, the slope between two texels isn't higher than this
    if (wp.y - a > 0.9) {
        return;
    }
    float b = soil_height(i + ivec2(1, 0)), c = soil_height(i + ivec2(0, 1)), d = soil_height(i + ivec2(1, 1));
    float h = wp.y - mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
    // splashes of mud and small plants reach higher in some places
    float side = (wp.x + wp.z) * 0.7;
    float top = 0.04 + 0.13 * vnoise(vec2(side, wp.x - wp.z) * 2.3);
    top += 0.17 * pow(vnoise(vec2(side * 9.0, wp.y * 6.0)), 2.0);
    float k = end * (1.0 - smoothstep(0.15 * top, top, h));
    if (k <= 0.0) {
        return;
    }
    vec4 soil = textureLod(sampler2D(soil_color, clamp_smp), uv, 0.0);
    float step_size = 2.0 * soil_area.w / SOIL_SIZE;
    vec3 up = normalize(vec3(a + c - b - d, 2.0 * step_size, a + b - c - d));
    color = mix(color, to_lin(soil.xyz), k);
    n = normalize(mix(n, up, k));
    ao = mix(ao, soil.w, k);
}
@end

@block fs_materials
layout(binding=3) uniform texture2DArray material_color;    // A: height
layout(binding=4) uniform texture2DArray material_normal;   // XY: normal, Z: ambient occlusion, W: roughness
layout(binding=3) uniform sampler repeat_smp;
@end
