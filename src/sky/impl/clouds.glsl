// LLM maintained
// Clouds: their shapes, and a picture of the whole sky, see sky_with_clouds() in sky.glsl.
@include ../../render/common.glsl
@include ../sky.glsl

@vs vs_clouds
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
@end

//=== cloud map: how thick the clouds are, it repeats after CLOUD_PERIOD ========
@fs fs_cloud_map
@include_block cloud_common
layout(binding=0) uniform cloud_map_params {
    vec4 size;          // x: of the texture
};
out vec4 frag_color;

float hash21(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float cloud_noise(vec2 p) {
    vec2 i = mod(floor(p), CLOUD_PERIOD), j = mod(i + 1.0, CLOUD_PERIOD), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(vec2(j.x, i.y)), f.x), mix(hash21(vec2(i.x, j.y)), hash21(j), f.x), f.y);
}

void main() {
    vec2 p = gl_FragCoord.xy / size.x * CLOUD_PERIOD;
    float sum = 0.0, amp = 0.5;
    for (int i = 0; i < 4; i++) {
        sum += amp * cloud_noise(p);
        // rotated and about twice as fine, only whole numbers keep the period
        p = mat2(2.0, 1.0, -1.0, 2.0) * p + 7.3;
        amp *= 0.5;
    }
    frag_color = vec4(sum, 0.0, 0.0, 1.0);
}
@end
@program cloud_map vs_clouds fs_cloud_map

//=== the picture of the sky ===================================================
@fs fs_cloud_dome
@include_block cloud_common
@include_block cloud_dome
@include_block hdr
layout(binding=0) uniform cloud_dome_params {
    vec4 dome_eye;      // w: size of the texture
    vec4 dome_sun;      // direction, w: number of steps
    vec4 dome_clouds;   // x: cloud cover, yz: movement, w: how far the shapes have changed
};
layout(binding=0) uniform texture2D cover_map;
layout(binding=1) uniform texture3D shape_map;  // R: large shapes, G: details
layout(binding=0) uniform sampler shape_smp;
out vec4 frag_color;

// the same for clouds with volume, higher values are higher clouds
float cloud_body(float thick, float amount) {
    return clamp((thick - 0.74 + 0.42 * amount) / 0.30, 0.0, 1.0);
}

float height_in_cloud(vec3 p) {
    return (p.y - CLOUD_BASE) / (CLOUD_TOP - CLOUD_BASE);
}

vec2 cover_uv(vec3 p) {
    return (p.xz * CLOUD_SCALE + dome_clouds.yz) / CLOUD_PERIOD;
}

// The rough form without noise, nothing is outside of it. Like a hill: flat at the bottom, and high in the middle.
// p: height above the ground in y
float rough(vec3 p) {
    float h = height_in_cloud(p);
    if (h <= 0.0 || h >= 1.0) {
        return 0.0;
    }
    vec2 uv = cover_uv(p);
    float thick = cloud_thick(textureLod(sampler2D(cover_map, shape_smp), uv, 0.0).x,
                              textureLod(sampler2D(cover_map, shape_smp), uv * CLOUD_GROUPS, 0.0).x);
    float cover = cloud_body(thick, dome_clouds.x);
    return cover - h * h * 0.75 - 0.25 * h - 0.4 * smoothstep(0.06, 0.0, h);
}

float density(vec3 p, float detail) {
    float form = rough(p);
    if (form <= 0.0) {
        return 0.0;
    }
    vec2 uv = cover_uv(p) * CLOUD_PERIOD / CLOUD_SCALE;
    // the noise is lower than wide, so that there are no towers
    vec3 q = vec3(uv.x, p.y * 1.7 - dome_clouds.w, uv.y);
    float shape = textureLod(sampler3D(shape_map, shape_smp), q / 4300.0, 0.0).x;
    float d = form - (1.0 - shape) * 0.55;
    if (d <= 0.0) {
        return 0.0;
    }
    if (detail > 0.0) {
        float fine = textureLod(sampler3D(shape_map, shape_smp), q / 950.0, 0.0).y;
        // round at the top, and like smoke at the bottom
        d -= detail * mix(1.0 - fine, fine, smoothstep(0.25, 0.05, height_in_cloud(p))) * 0.23;
    }
    d = clamp(d * 3.2, 0.0, 1.0);
    return d * (0.4 + 0.6 * d);
}

float phase(float c, float g) {
    float k = 1.0 + g * g - 2.0 * g * c;
    return (1.0 - g * g) / (k * sqrt(k));
}

// distance to a height above the ground, along a ray which starts at the eye
float distance_to(vec3 d, float height) {
    float b = EARTH_RADIUS * d.y;
    return -b + sqrt(b * b + 2.0 * EARTH_RADIUS * (height - dome_eye.y));
}

vec3 at(vec3 d, float t) {
    vec3 p = dome_eye.xyz + d * t;
    p.y += t * t * (1.0 - d.y * d.y) / (2.0 * EARTH_RADIUS);
    return p;
}

void main() {
    vec3 d = dome_direction(gl_FragCoord.xy / dome_eye.w);
    float from_dist = distance_to(d, CLOUD_BASE), to = distance_to(d, CLOUD_TOP);
    to = min(to, from_dist + 12000.0);
    float small = clamp((to - from_dist) / 80.0, 14.0, 90.0), big = small * 4.0, size = big;
    // hides the steps
    float start = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float detail = smoothstep(45000.0, 9000.0, from_dist);
    float c = dot(d, dome_sun.xyz);
    vec3 phases = vec3(0.6 * phase(c, 0.62) + 0.4 * phase(c, -0.15), 0.7 * phase(c, 0.4) + 0.3 * phase(c, -0.1), 1.0);
    float through = 1.0, sun = 0.0, sky = 0.0;
    float t = from_dist;
    int empty = 0;
    // large steps through clear air, and small ones in the clouds
    for (float i = 0.0; i < dome_sun.w && t < to; i++) {
        vec3 p = at(d, t);
        if (size == big) {
            if (rough(p) <= 0.0) {
                t += big;
                continue;
            }
            // the border is behind us
            size = small;
            t = max(t - big + start * small, from_dist);
            empty = 0;
            p = at(d, t);
        }
        float dens = density(p, detail);
        if (dens > 0.0) {
            empty = 0;
            float depth = 0.0, dist = 0.0, len = 28.0;
            for (int j = 0; j < 6; j++) {
                depth += density(p + dome_sun.xyz * (dist + 0.5 * len), j < 3 ? detail : 0.0) * len;
                dist += len;
                len *= 1.7;
            }
            depth *= 0.032;
            // light which was scattered many times goes deeper into the cloud
            float light = dot(phases * vec3(0.34, 0.24, 0.17), exp(-depth * vec3(1.0, 0.35, 0.08)));
            // edges are darker from the side of the sun, there's nothing behind which scatters more light
            light *= mix(1.0, 1.0 - exp(-dens * 4.0 - 0.6), 0.5);
            float h = (p.y - CLOUD_BASE) / (CLOUD_TOP - CLOUD_BASE);
            float after = through * exp(-dens * 0.045 * size);
            sun += light * (through - after);
            sky += mix(0.35, 1.0, sqrt(h)) * (through - after);
            through = after;
            if (through < 0.01) {
                through = 0.0;
                break;
            }
        } else if (++empty > 6 && rough(p) <= 0.0) {
            size = big;
        }
        t += size;
    }
    frag_color = vec4(hdr_encode(vec3(sun, 0.0, 0.0)).x, sky, through, 1.0);
}
@end
@program cloud_dome vs_clouds fs_cloud_dome
