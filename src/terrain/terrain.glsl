// LLM maintained
@include ../render/common.glsl

@vs vs_terrain
@glsl_options fixup_clipspace
@include_block vs_common
layout(binding=2) uniform chunk_params {
    vec4 chunk;         // xy: corner, z: distance between vertices
    vec4 morph;         // x: start, y: 1 / range
};
in uvec4 grid;
in vec2 height;
in vec4 normal;
in vec4 info;
out vec3 world_pos;
out vec3 vnormal;
out vec4 vinfo;

void main() {
    vec2 p = chunk.xy + vec2(grid.xy) * chunk.z;
    float d = distance(vs_eye.xyz, vec3(p.x, height.x, p.y));
    float m = clamp((d - morph.x) * morph.y, 0.0, 1.0);
    vec3 wp = vec3(p.x, mix(height.x, height.y, m), p.y);
    // far away, the trees are part of the terrain
    float canopy = info.x * 32.0 * smoothstep(1500.0, 2100.0, d);
    wp.y += canopy;
    world_pos = wp;
    vnormal = normal.xyz;
    vinfo = vec4(canopy, info.yzw * 16.0 - 4.0);
    gl_Position = to_clip(wp);
}
@end

@fs fs_terrain
@include_block fs_common
@include_block fs_materials
layout(binding=5) uniform texture2D control_map;
layout(binding=6) uniform texture2D albedo_map;
layout(binding=7) uniform texture2D normal_map;
// the surroundings, with a lower resolution
layout(binding=8) uniform texture2D outer_control_map;
layout(binding=9) uniform texture2D outer_albedo_map;
layout(binding=10) uniform texture2D outer_normal_map;
// from above, for the area of the wide shadow map: how much light from the sky reaches the ground between the trees
layout(binding=11) uniform texture2D ground_map;
layout(binding=4) uniform sampler nearest_smp;
layout(binding=5) uniform sampler map_smp;
in vec3 world_pos;
in vec3 vnormal;
in vec4 vinfo;
out vec4 frag_color;

struct surface { vec3 color; vec2 bump; float ao; float height; };

surface sample_material(float layer, vec2 uv, float mip_bias) {
    vec4 c = texture(sampler2DArray(material_color, repeat_smp), vec3(uv, layer), mip_bias);
    vec4 n = texture(sampler2DArray(material_normal, repeat_smp), vec3(uv, layer), mip_bias);
    return surface(to_lin(c.xyz), n.xy * 2.0 - 1.0, n.z, c.w);
}

// two sizes and directions, so that the repetition isn't visible
surface sample_ground(float layer, vec2 p, float n) {
    surface a = sample_material(layer, p * 0.4, 0.0);
    surface b = sample_material(layer, mat2(0.8, 0.6, -0.6, 0.8) * p * 0.117, 0.0);
    float t = 0.25 + 0.5 * n;
    b.bump = b.bump * mat2(0.8, 0.6, -0.6, 0.8);
    return surface(mix(a.color, b.color, t), mix(a.bump, b.bump, t), mix(a.ao, b.ao, t), a.height);
}

surface blend(surface a, surface b, float t) {
    // the higher parts of the new material appear first
    float k = clamp(t * 2.0 - 1.0 + (b.height - a.height * 0.5) * 2.0 * t * (1.0 - t) * 2.0 + t * (1.0 - t), 0.0, 1.0);
    k = t <= 0.0 ? 0.0 : (t >= 1.0 ? 1.0 : k);
    return surface(mix(a.color, b.color, k), mix(a.bump, b.bump, k), mix(a.ao, b.ao, k), mix(a.height, b.height, k));
}

float open_sky(vec3 wp) {
    vec2 p = (wp.xz - wide_center.xz) / wide_center.w;
    float end = smoothstep(0.75, 0.93, length(p));
    return mix(textureLod(sampler2D(ground_map, clamp_smp), p * 0.5 + 0.5, 0.0).x, 1.0, end);
}

// The ground between the detail close to the camera and the colors in the map: dry and wet spots, and fields
// where the crop doesn't grow everywhere. 'above' is the height above the surroundings in meters, 'size' the size of a
// pixel on the ground.
vec3 patches(vec3 wp, vec3 color, float slope, float above, float size) {
    vec2 p = wp.xz, q = mat2(0.8, 0.6, -0.6, 0.8) * p;
    float large = vnoise(q * 0.016), mid = vnoise(p * 0.047);
    // everything which is smaller than a pixel would flicker
    float small = mix(vnoise(q * 0.15), 0.5, smoothstep(1.5, 5.0, size));
    float green = color.y / max(color.x, 0.001), grass = smoothstep(0.82, 1.02, green);
    float spots = (large - 0.5) * 0.9 + (mid - 0.5) * 0.9 + (small - 0.5) * 0.55;
    // water collects in the hollows, and the ground on the ridges is thin
    float dry = spots + clamp(above * 0.16, -0.7, 0.45) + 0.5 * (slope - 0.12);
    vec3 meadow = mix(vec3(1.0), vec3(1.62, 1.42, 1.28),
        smoothstep(0.02, 0.62, dry) * (0.4 + 0.6 * smoothstep(0.9, 1.2, green)));
    meadow = mix(meadow, vec3(0.50, 0.62, 0.52), 1.0 - smoothstep(-0.60, -0.02, dry));
    vec3 field = vec3(1.0 + 0.55 * spots) * mix(vec3(1.0), vec3(0.93, 1.0, 0.95), 1.0 - smoothstep(-0.6, 0.0, spots));
    return mix(field, meadow, grass);
}

void main() {
    vec3 wp = world_pos;
    vec2 p = wp.xz;
    float dist = distance(wp, eye.xyz);
    vec2 uv = p / world_size + 0.5;
    // Next to the border, the maps are mirrored. MIRROR_START and MIRROR_END in landcover.h.
    float outside = smoothstep(20.0, 120.0, length(max(abs(p) - 0.5 * world_size, 0.0)));
    vec2 dx = dFdx(uv), dy = dFdy(uv), outer_uv = (uv - 0.5) * 0.2 + 0.5;
    vec4 macro = vec4(0.0), nmap = vec4(0.0);
    vec2 outer_bend = vec2(0.0);
    if (outside < 1.0) {
        macro = textureGrad(sampler2D(albedo_map, map_smp), uv, dx, dy);
        nmap = textureGrad(sampler2D(normal_map, map_smp), uv, dx, dy);
    }
    if (outside > 0.0) {
        // The pixels are 50 m large: irregular and narrow borders between them hide this from close up.
        outer_bend = vec2(vnoise(p * 0.03), vnoise(p * 0.03 + 31.0));
        outer_bend += 0.3 * vec2(vnoise(p * 0.2), vnoise(p * 0.2 + 7.0));
        outer_bend = (outer_bend - 0.65) / 1024.0;
        vec2 texel = (outer_uv + outer_bend) * 1024.0 - 0.5;
        float soft = min(0.06 + 200.0 * length(max(abs(dx), abs(dy))), 0.5);
        vec2 sharp_uv = (floor(texel) + 0.5 + smoothstep(0.5 - soft, 0.5 + soft, fract(texel))) / 1024.0;
        macro = mix(macro, textureGrad(sampler2D(outer_albedo_map, map_smp), sharp_uv, dx * 0.2, dy * 0.2), outside);
        nmap = mix(nmap, textureGrad(sampler2D(outer_normal_map, map_smp), outer_uv, dx * 0.2, dy * 0.2), outside);
    }
    macro.xyz = to_lin(macro.xyz);
    vec3 macro_n = vec3(nmap.x * 2.0 - 1.0, 0.0, nmap.z * 2.0 - 1.0);
    macro_n.y = sqrt(max(1.0 - dot(macro_n, macro_n), 0.05));
    float near = 1.0 - smoothstep(90.0, 260.0, dist);
    vec3 n = normalize(mix(macro_n, vnormal, near));
    float detail = 1.0 - smoothstep(150.0, 600.0, dist);

    vec3 color = macro.xyz;
    float ao = nmap.y;
    if (detail > 0.0) {
        float n1 = vnoise(p * 0.31), n2 = vnoise(p * 1.7);
        // irregular borders between the fields
        vec2 jitter = (vec2(vnoise(p * 0.8), vnoise(p * 0.8 + 31.0)) - 0.5) * 1.1
            + (vec2(n2, vnoise(p * 1.7 + 17.0)) - 0.5) * 0.35;
        vec4 control = textureLod(sampler2D(control_map, nearest_smp), uv + jitter / 2048.0, 0.0);
        if (outside > n1) {
            vec2 bend = outer_bend + jitter * 0.03 / 1024.0;
            control = textureLod(sampler2D(outer_control_map, nearest_smp), outer_uv + bend, 0.0);
        }
        int bits = int(control.y * 255.0 + 0.5);
        int land = bits & 15;
        float angle = (float(bits >> 4) + 0.5) / 16.0 * 3.14159265;
        vec2 dir = vec2(cos(angle), sin(angle));
        vec2 row = vec2(dot(p, vec2(-dir.y, dir.x)), dot(p, dir));
        surface s;
        vec3 tint = vec3(1.0);
        if (land == 0) {
            float forest = smoothstep(0.25, 0.6, control.x + 0.3 * (n1 - 0.5));
            surface grass = sample_ground(0.0, p, n1);
            surface litter = sample_ground(1.0, p * 2.1, n1);
            litter.color = mix(litter.color, vec3(dot(litter.color, vec3(0.3, 0.6, 0.1))), 0.35);
            s = blend(grass, litter, forest);
        } else if (land == 3 || land == 4 || land == 5) {
            s = sample_material(5.0, row * 0.4, 0.0);
            tint = land == 4 ? vec3(0.76, 0.76, 0.68) : (land == 3 ? vec3(0.95, 0.88, 0.75) : vec3(1.0));
            // dark soil between the stalks, but far away the ground is the only thing which is drawn
            tint *= land == 5 ? 1.0 : mix(0.45, 1.0, smoothstep(15.0, 50.0, dist));
        } else if (land == 6) {
            s = sample_ground(2.0, row, n1);
            float ridge = sin(row.x * 7.5);
            float fade = 1.0 - smoothstep(40.0, 140.0, dist);
            s.bump += vec2(-dir.y, dir.x) * cos(row.x * 7.5) * 0.45 * fade;
            s.ao *= 1.0 - 0.35 * fade * (0.5 - 0.5 * ridge);
        } else if (land == 9) {
            s = blend(sample_ground(0.0, p, n1), sample_ground(3.0, p * 2.2, n1),
                smoothstep(0.30, 0.60, n1 * 0.7 + n2 * 0.3));
        } else {
            s = sample_ground(0.0, p, n1);
            tint = land == 1 ? vec3(0.94, 1.02, 0.92) : (land == 7 ? vec3(1.2, 1.05, 0.85) : vec3(1.0));
            if (land == 7) {
                s = blend(s, sample_ground(2.0, p, n1), 0.55 * smoothstep(0.5, 0.8, n1));
            }
        }
        s.color *= tint;
        // tufts of dry grass
        if (land == 0 || land == 1 || land == 2 || land >= 7) {
            float dry = smoothstep(0.50, 0.80, n2 * 0.5 + n1 * 0.3 + 0.2 * vnoise(p * 0.06));
            s.color = mix(s.color, s.color * vec3(1.75, 1.40, 1.15), dry);
        }
        // stripes in the direction of the plow
        if (land >= 3 && land <= 6) {
            float stripes = vnoise(row * vec2(0.42, 0.013)) * 0.6 + vnoise(row * vec2(1.3, 0.04) + 9.0) * 0.4;
            s.color *= 0.72 + 0.56 * stripes;
        }
        // ridge and furrow: old fields are never flat
        if (land >= 1 && land <= 7) {
            s.bump += vec2(-dir.y, dir.x) * cos(row.x * 1.05) * (land == 1 || land == 2 ? 0.03 : 0.08);
        }
        float edge = (n1 - 0.5) * 0.9 + (n2 - 0.5) * 0.5;
        float road = 1.0 - smoothstep(-0.9, 0.7, vinfo.y + edge);
        if (road > 0.0) {
            surface r = sample_ground(3.0, p * 2.2, n1);
            // grass between the wheel tracks
            r.color = mix(r.color, r.color * vec3(0.75, 0.85, 0.55), smoothstep(0.55, 0.75, n1 * 0.5 + n2 * 0.5));
            s = blend(s, r, road);
        }
        float shore = 1.0 - smoothstep(-0.2, 0.9, vinfo.z + edge * 0.8);
        if (shore > 0.0) {
            // gravel, darker where it's wet
            surface r = sample_material(3.0, p * 0.95, 0.0);
            r.color = mix(r.color, vec3(dot(r.color, vec3(0.3, 0.6, 0.1))), 0.6);
            r.color *= mix(vec3(0.85), vec3(0.42, 0.44, 0.38), smoothstep(0.4, -0.3, vinfo.z));
            s = blend(s, r, shore);
        }
        float slope = 1.0 - min(n.y, macro_n.y);
        float rock = smoothstep(0.24, 0.36, slope + 0.22 * (n1 - 0.5) + 0.08 * (n2 - 0.5));
        if (rock > 0.0) {
            surface rx = sample_material(4.0, wp.zy * 0.45, 0.0);
            surface rz = sample_material(4.0, wp.xy * 0.45, 0.0);
            float k = smoothstep(0.35, 0.65, abs(n.z) / (abs(n.x) + abs(n.z) + 0.001));
            surface r = surface(mix(rx.color, rz.color, k), mix(rx.bump, rz.bump, k),
                0.4 + 0.6 * mix(rx.ao, rz.ao, k), mix(rx.height, rz.height, k));
            s = blend(s, r, rock);
        }
        // the color map adds large scale variation
        vec3 relative = macro.xyz / max(dot(macro.xyz, vec3(0.3, 0.6, 0.1)), 0.01);
        color = mix(macro.xyz, mix(s.color, s.color * relative, 0.25), detail * 0.75);
        ao *= mix(1.0, s.ao, detail * 0.9);
        n = normalize(n + vec3(s.bump.x, 0.0, s.bump.y) * 0.9 * detail);
        ao *= mix(1.0, 0.72, control.x * smoothstep(0.3, 0.6, control.x) * detail);
    }
    float open_land = sky_axis.z * (1.0 - smoothstep(0.10, 0.35, macro.w));
    if (open_land > 0.0) {
        float size = world_size * length(max(abs(dx), abs(dy)));
        float slope = length(macro_n.xz) / macro_n.y;
        vec3 factor = patches(wp, macro.xyz, slope, (nmap.y - 0.85) / 0.035, size);
        // not on rocks, and less where the plants have their own colors
        open_land *= (1.0 - smoothstep(0.5, 0.8, slope)) * mix(0.45, 1.0, smoothstep(30.0, 160.0, dist));
        color *= mix(vec3(1.0), factor, open_land);
    }
    if (vinfo.x > 1.0) {
        // tree tops
        float a = vnoise(p * 0.11), b = vnoise(p * 0.043 + 9.0);
        float fade = 1.0 - smoothstep(3000.0, 9000.0, dist);
        ao *= mix(0.75, 0.35 + 0.85 * a, fade);
        color *= 0.75 + 0.5 * b;
        n = normalize(n + vec3(a - 0.5, 0.25, vnoise(p * 0.11 + 40.0) - 0.5) * 1.1 * fade);
    }
    // The feet of trees and houses. Close to the camera, the grass would be brighter than the ground.
    float open = open_sky(wp) * mix(0.55, 1.0, smoothstep(0.0, 4.5, nmap.w * 16.0 - 4.0));
    open = mix(1.0, open, smoothstep(40.0, 110.0, dist));
    ao *= 0.1 + 0.9 * open;
    float shadow = sun_shadow(wp, n) * (0.5 + 0.5 * open);
    float light = max(dot(n, sun_dir.xyz), 0.0) * shadow;
    vec3 c = color * (sun_color.xyz * light + ambient_light(n) * ao);
    frag_color = finish(c, wp);
}
@end
@program terrain vs_terrain fs_terrain
