// LLM maintained
@include ../../render/common.glsl
@include rock.glsl

@vs vs_terrain
@glsl_options fixup_clipspace
@include_block vs_common
@include_block vs_block
// chunk_vertex_t in terrain.c
#if COMPUTE
struct chunk_vertex_t {
    float height, morph;
    uint normal, info;
};
layout(binding=17) readonly buffer block_verts_ssbo { chunk_vertex_t block_verts[]; };
vec2 height;
vec4 normal, info;
void load_vertex() {
    chunk_vertex_t v = block_verts[block_vertex()];
    height = vec2(v.height, v.morph);
    normal = unpackSnorm4x8(v.normal);
    info = unpackUnorm4x8(v.info);
}
#else
layout(location=0) in vec2 height;
layout(location=1) in vec4 normal;
layout(location=2) in vec4 info;
void load_vertex() { }
#endif
out vec3 world_pos;
out vec3 vnormal;
out vec4 vinfo;
out vec4 vdetail;       // x: how worn a road is, y: how much of the detail is visible, z: 1 at the top of the grain,
                        // w: height of the grain
out vec3 vwind;         // the same everywhere, xy: direction, z: strength

const int SIDE = 49;    // VERTS_PER_SIDE in terrain.c

// position in the chunk in quads. The skirt comes after the grid, see init_blocks() in terrain.c
vec2 grid_pos() {
    int i = gl_VertexIndex, k = i - SIDE * SIDE;
    if (k < 0) {
        return vec2(float(i % SIDE), float(i / SIDE));
    }
    float along = float(k % SIDE), end = float(SIDE - 1);
    int side = k / SIDE;
    return side < 2 ? vec2(along, side == 0 ? 0.0 : end) : vec2(side == 2 ? 0.0 : end, along);
}

void main() {
    load_vertex();
    // chunk: xy: corner, z: distance between vertices, w: 1 or 2 in the detail levels, otherwise <= 0
    // morph: x: start, y: 1 / range, z: distance where the last plants end
    vec4 chunk = block[0], morph = block[1];
    vec2 p = chunk.xy + grid_pos() * chunk.z;
    float d = distance(vs_eye.xyz, vec3(p.x, height.x, p.y));
    float m = clamp((d - morph.x) * morph.y, 0.0, 1.0);
    vec3 wp = vec3(p.x, mix(height.x, height.y, m), p.y);
    // far away, the trees are part of the terrain
    float canopy = chunk.w > 0.0 ? 0.0 : info.x * 32.0 * smoothstep(1500.0, 2100.0, d);
    wp.y += canopy;
    // Far away, the terrain is the top of the grain. It only sinks where all plants have their full height and hide it,
    // see vs_plant. The grass of a meadow gets smaller with the distance, so it's replaced slowly.
    float crop = normal.w * 2.0;
    float raised = crop > 0.5 ? smoothstep(CROP_LOW, CROP_FULL, d / morph.z) : smoothstep(0.35, 1.0, d / morph.z);
    wp.y += crop * raised * (1.0 - smoothstep(500.0, 900.0, d));
    vdetail = vec4(info.x, clamp(chunk.w - m, 0.0, 1.0), raised, crop);
    vwind = wind.xyz;
    world_pos = wp;
    vnormal = normal.xyz;
    vinfo = vec4(canopy, info.yzw * 16.0 - 4.0);
    gl_Position = to_clip(wp);
}
@end

@block fs_ground
@include_block ground_cover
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
in vec4 vdetail;
in vec3 vwind;

// two sizes and directions, so that the repetition isn't visible
surface sample_ground(float layer, vec2 p, float n) {
    surface a = sample_material(layer, p * 0.4, 0.0);
    surface b = sample_material(layer, mat2(0.8, 0.6, -0.6, 0.8) * p * 0.117, 0.0);
    float t = 0.25 + 0.5 * n;
    b.bump = b.bump * mat2(0.8, 0.6, -0.6, 0.8);
    return surface(mix(a.color, b.color, t), mix(a.bump, b.bump, t), mix(a.ao, b.ao, t), a.height);
}

// Fallen leaves would be too large in the second one of sample_ground(), so there are patches of two similar sizes.
surface sample_leaves(vec2 p, float n) {
    surface a = sample_material(28.0, p * 0.84, 0.0);
    surface b = sample_material(28.0, mat2(0.8, 0.6, -0.6, 0.8) * p * 0.71, 0.0);
    b.bump = b.bump * mat2(0.8, 0.6, -0.6, 0.8);
    float t = smoothstep(0.40, 0.60, n);
    return surface(mix(a.color, b.color, t), mix(a.bump, b.bump, t), mix(a.ao, b.ao, t), mix(a.height, b.height, t));
}

// Hooves have a size which everybody knows, so they are also in patches of two similar sizes.
surface sample_road(vec2 p, float n) {
    surface a = sample_material(3.0, p * 0.62, 0.0);
    surface b = sample_material(3.0, mat2(0.8, 0.6, -0.6, 0.8) * p * 0.45, 0.0);
    b.bump = b.bump * mat2(0.8, 0.6, -0.6, 0.8);
    float t = smoothstep(0.35, 0.65, n);
    return surface(mix(a.color, b.color, t), mix(a.bump, b.bump, t), mix(a.ao, b.ao, t), mix(a.height, b.height, t));
}

// The land types can't be mixed, so the sampler of this map has no filter. The density of the forest needs one.
float forest_density(vec2 uv) {
    vec2 st = uv * 2048.0 - 0.5, f = fract(st), lo = (floor(st) + 0.5) / 2048.0, hi = lo + 1.0 / 2048.0;
    float a = textureLod(sampler2D(control_map, nearest_smp), lo, 0.0).x;
    float b = textureLod(sampler2D(control_map, nearest_smp), vec2(hi.x, lo.y), 0.0).x;
    float c = textureLod(sampler2D(control_map, nearest_smp), vec2(lo.x, hi.y), 0.0).x;
    float d = textureLod(sampler2D(control_map, nearest_smp), hi, 0.0).x;
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float open_sky(vec3 wp) {
    vec2 p = (wp.xz - wide_center.xz) / wide_center.w;
    float end = smoothstep(0.75, 0.93, length(p));
    return mix(textureLod(sampler2D(ground_map, clamp_smp), p * 0.5 + 0.5, 0.0).x, 1.0, end);
}

// the kind of ground for each land type, without roads, forests, streams and rocks
const int LAND_COVER[12] = int[12](
    COVER_WILD, COVER_MEADOW, COVER_PASTURE, COVER_FIELD, COVER_FIELD, COVER_STUBBLE, COVER_SOIL,
    COVER_FALLOW, COVER_PASTURE, COVER_YARD, COVER_SPOIL, COVER_CLEARED
);

// height of the plants, more than in a meadow
const float MIN_GRAIN = 0.36, MAX_GRAIN = 1.3;
const vec3 GRAIN_COLOR = vec3(0.215, 0.160, 0.080);

bool is_grain(vec4 control) {
    int land = int(control.y * 255.0 + 0.5) & 15;
    return land == 3 || land == 4;
}

// At the border of a field, the raised terrain is a steep slope. This is the direction in which the grain gets higher,
// its length is the slope.
vec2 grain_slope(vec2 p, float height) {
    vec2 px = dFdx(p), py = dFdy(p);
    float hx = dFdx(height), hy = dFdy(height), det = px.x * py.y - px.y * py.x;
    return abs(det) < 1e-12 ? vec2(0.0) : vec2(hx * py.y - hy * px.y, hy * px.x - hx * py.x) / det;
}

const float BED = 1.05;        // the beds in the fields are 6 m wide

// How many low plants grow there: heather, bilberries, high grass. Not in fields and below trees.
const float LAND_ROUGH[12] = float[12](1.0, 0.3, 0.75, 0.0, 0.0, 0.0, 0.0, 0.6, 0.2, 0.2, 0.55, 1.0);

float clump_height(vec2 p) {
    return smoothstep(0.42, 0.78, vnoise(p * 0.17) * 0.55 + vnoise(p * 0.47 + 7.0) * 0.45);
}

// Clumps of low plants. From far away, one side of them is lit and the other one is dark. Up close, only their color is
// left, so they don't disappear when the player comes closer.
void draw_clumps(inout vec3 color, inout vec3 n, inout float ao, vec2 p, int land, float seen, float dist) {
    float high = clump_height(p), lum = dot(color, vec3(0.3, 0.6, 0.1));
    // stones on the heaps of a mine, plants everywhere else
    vec3 clump = land == 10 ? color * 1.3 : lum * vec3(0.36, 0.48, 0.20);
    float strength = mix(0.75, 0.95, smoothstep(30.0, 250.0, dist));
    color = mix(color * (1.0 + 0.15 * seen), clump, strength * high * seen);
    float relief = seen * smoothstep(50.0, 330.0, dist);
    if (relief > 0.0) {
        vec2 to_sun = normalize(sun_dir.xz + 0.001);
        float rise = high - clump_height(p + to_sun * 1.3);
        n = normalize(n + vec3(to_sun.x, 0.0, to_sun.y) * rise * 0.9 * relief);
        ao *= 1.0 - 0.4 * max(-rise, 0.0) * relief;
    }
}

// Fields were plowed in narrow beds, always towards the middle, so there's a furrow between two of them. 'angle' is the
// direction of the rows.
void draw_field(inout vec3 color, inout vec3 n, vec2 p, int land, float angle, float seen, float dist) {
    vec2 dir = vec2(cos(angle), sin(angle)), across = vec2(-dir.y, dir.x), row = vec2(dot(p, across), dot(p, dir));
    float far = smoothstep(50.0, 330.0, dist), phase = row.x * BED, furrow = smoothstep(0.55, 1.0, -sin(phase));
    float spots = vnoise(row * vec2(0.13, 0.06)) * 0.6 + vnoise(p * 0.31 + 3.0) * 0.4;
    float lum = dot(color, vec3(0.3, 0.6, 0.1));
    vec3 weeds = lum * vec3(0.62, 0.78, 0.30);
    float relief = 0.05;
    if (land == 3 || land == 4) {
        // the wind and the rain press the grain down here and there, and where it's thin one sees the weeds
        color *= 1.0 + seen * (0.30 * smoothstep(0.56, 0.68, spots) - 0.30 * furrow);
        color = mix(color, weeds, 0.65 * seen * smoothstep(0.42, 0.28, spots));
        // waves move over the field
        vec2 w = vec2(dot(p, vwind.xy) - 7.0 * eye.w, dot(p, vec2(-vwind.y, vwind.x)));
        float wave = vnoise(w * vec2(0.09, 0.030)) + 0.6 * vnoise(w * vec2(0.24, 0.07) + 17.0) - 0.8;
        color *= 1.0 + 0.32 * wave * min(vwind.z, 1.5) * seen * far;
    } else if (land == 5) {
        // each man with a scythe or a sickle leaves a strip
        float strip = vnoise(vec2(row.x * 0.55, row.y * 0.012)) - 0.5;
        color *= 1.0 + 0.45 * seen * strip;
        color = mix(color, weeds, seen * max(0.60 * furrow, 0.70 * smoothstep(0.58, 0.72, spots)));
    } else {
        // wet earth is dark
        color *= 1.0 + seen * (0.9 * (spots - 0.5) - 0.35 * furrow);
        relief = 0.16;
    }
    n = normalize(n + vec3(across.x, 0.0, across.y) * cos(phase) * relief * seen * far);
}

// From far away, the textures are only a color, and the maps have no detail smaller than 5 m. This is what one sees in
// between. 'bits' is the pixel of the control map which the textures use, -1 without textures.
void draw_structure(inout vec3 color, inout vec3 n, inout float ao, vec2 p, vec2 uv, int bits, float dist) {
    // it would flicker when it's smaller than two pixels
    vec2 px = max(abs(dFdx(p)), abs(dFdy(p)));
    float seen = 1.0 - smoothstep(0.8, 3.5, max(px.x, px.y));
    seen *= smoothstep(0.5, 3.0, min(vinfo.y, vinfo.z));
    if (seen <= 0.0) {
        return;
    }
    if (bits < 0) {
        // hides the cells of the map
        vec2 jitter = (vec2(vnoise(p * 0.23), vnoise(p * 0.23 + 31.0)) - 0.5) * 2.5;
        bits = int(textureLod(sampler2D(control_map, nearest_smp), uv + jitter / 2048.0, 0.0).y * 255.0 + 0.5);
    }
    int land = min(bits & 15, 11);
    seen *= 1.0 - smoothstep(0.25, 0.50, forest_density(uv));
    if (seen > 0.0 && LAND_ROUGH[land] > 0.0) {
        draw_clumps(color, n, ao, p, land, seen * LAND_ROUGH[land], dist);
    } else if (seen > 0.0) {
        draw_field(color, n, p, land, (float(bits >> 4) + 0.5) / 16.0 * 3.14159265, seen, dist);
    }
}

// 'feet': 0 where trees and houses are, 'soft': how much of it is grass, 'cover': see fs_soil_map
void ground(out vec3 color, out vec3 n, out float ao, out float feet, out float soft, out vec4 cover) {
    vec3 wp = world_pos;
    vec2 p = wp.xz;
    float dist = distance(wp, eye.xyz);
    vec2 uv = p / world_size + 0.5;
    // Next to the border, the maps are mirrored. MIRROR_START and MIRROR_END in landcover.h.
    float outside = smoothstep(20.0, 120.0, length(max(abs(p) - 0.5 * world_size, 0.0)));
    vec2 dx = dFdx(uv), dy = dFdy(uv), outer_uv = (uv - 0.5) * 0.2 + 0.5;
    vec4 macro_color = vec4(0.0), nmap = vec4(0.0);
    vec2 outer_bend = vec2(0.0);
    if (outside < 1.0) {
        macro_color = textureGrad(sampler2D(albedo_map, map_smp), uv, dx, dy);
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
        const vec4 outer = textureGrad(sampler2D(outer_albedo_map, map_smp), sharp_uv, dx * 0.2, dy * 0.2);
        macro_color = mix(macro_color, outer, outside);
        nmap = mix(nmap, textureGrad(sampler2D(outer_normal_map, map_smp), outer_uv, dx * 0.2, dy * 0.2), outside);
    }
    macro_color.xyz = to_lin(macro_color.xyz);
    vec3 macro_n = vec3(nmap.x * 2.0 - 1.0, 0.0, nmap.z * 2.0 - 1.0);
    macro_n.y = sqrt(max(1.0 - dot(macro_n, macro_n), 0.05));
    float near = 1.0 - smoothstep(90.0, 260.0, dist);
    n = normalize(mix(macro_n, vnormal, near));
    float detail = 1.0 - smoothstep(60.0, 400.0, dist);

    color = macro_color.xyz;
    ao = nmap.y;
    feet = smoothstep(0.0, 4.5, nmap.w * 16.0 - 4.0);
    soft = 1.0;
    cover = vec4(0.0);
    vec2 uphill = grain_slope(p, vdetail.w);
    float steep = length(uphill);
    uphill /= max(steep, 1e-4);
    int bits = -1;
    if (detail > 0.0) {
        float n1 = vnoise(p * 0.31), n2 = vnoise(p * 1.7);
        // irregular borders between the fields
        vec2 jitter = (vec2(vnoise(p * 0.8), vnoise(p * 0.8 + 31.0)) - 0.5) * 1.1
            + (vec2(n2, vnoise(p * 1.7 + 17.0)) - 0.5) * 0.35;
        vec4 control = textureLod(sampler2D(control_map, nearest_smp), uv + jitter / 2048.0, 0.0);
        control.x = forest_density(uv + jitter / 2048.0);
        if (outside > n1) {
            vec2 bend = outer_bend + jitter * 0.03 / 1024.0;
            control = textureLod(sampler2D(outer_control_map, nearest_smp), outer_uv + bend, 0.0);
        }
        // Where the terrain is raised, there's grain, and nowhere else. An irregular border would run up and down the
        // slope at the border of the field. From far away, one would see the cells of the map instead.
        bool raised = vdetail.z > 0.05 + 0.2 * n1 && outside <= n1 && dist < 80.0 + 80.0 * n1;
        bool grain = vdetail.w > MIN_GRAIN;
        if (raised && is_grain(control) != grain) {
            // on the slope, it's the ground at its upper or lower end
            float to_end = (grain ? vdetail.w - MAX_GRAIN : vdetail.w) / max(steep, 0.05);
            vec2 end = p - uphill * (steep > 0.05 ? to_end : 0.0);
            control = textureLod(sampler2D(control_map, nearest_smp), end / world_size + 0.5, 0.0);
        }
        bits = int(control.y * 255.0 + 0.5);
        int land = bits & 15;
        if (raised && is_grain(control) != grain) {
            land = grain ? 3 : 7;
            bits = (bits & 240) | land;
        }
        float angle = (float(bits >> 4) + 0.5) / 16.0 * 3.14159265;
        vec2 dir = vec2(cos(angle), sin(angle));
        vec2 row = vec2(dot(p, vec2(-dir.y, dir.x)), dot(p, dir));
        // where two kinds of ground are mixed, each pixel of the map has one of them
        int kind = LAND_COVER[min(land, 11)];
        float pick = 0.25 + 0.5 * hash21(floor(p * 8.0));
        surface s;
        vec3 tint = vec3(1.0), rock_bump = vec3(0.0);
        // grass and needles are mixed at the edge of a forest, also where a meadow starts there
        float litter = land <= 2 ? smoothstep(0.12, 0.78, control.x + 0.45 * (n1 - 0.5) + 0.35 * (n2 - 0.5)) : 0.0;
        if (land == 0) {
            s = sample_ground(0.0, p, n1);
        } else if (land == 3 || land == 4 || land == 5) {
            s = sample_material(5.0, row * 0.4, 0.0);
            tint = land == 4 ? vec3(0.76, 0.76, 0.68) : (land == 3 ? vec3(0.95, 0.88, 0.75) : vec3(1.0));
            // dark soil between the stalks, but far away the ground is the only thing which is drawn
            tint *= land == 5 ? 1.0 : mix(0.45, 1.0, vdetail.z);
            float side = raised && grain ? smoothstep(0.15, 0.45, steep) * smoothstep(120.0, 70.0, dist) : 0.0;
            if (side > 0.0) {
                // The stalks at the border of the field, the thin ones are only visible from nearby.
                float along = dot(p, vec2(-uphill.y, uphill.x)), high = vdetail.w * vdetail.z / MAX_GRAIN;
                float thin = clamp(1.3 - 12.0 * fwidth(along), 0.0, 1.0);
                float stalks = 0.5 * vnoise(vec2(along * 6.0, high * 0.7));
                stalks += 0.5 * mix(0.5, vnoise(vec2(along * 12.0, high)), thin);
                // it's dark at the lower end
                float top = smoothstep(0.1, 0.9, high);
                vec3 straw = GRAIN_COLOR * mix(0.35, 1.0, top) * (0.20 + 1.5 * stalks);
                s = surface(mix(s.color, straw, side), s.bump * (1.0 - side), mix(s.ao, 1.0, side), s.height);
                tint = mix(tint, land == 4 ? vec3(0.80, 0.86, 0.85) : vec3(1.0), side);
                // the map also has the color of the ground beside the field here
                vec2 inside = p + uphill * ((MAX_GRAIN - vdetail.w) / steep + 3.0);
                vec4 c = textureLod(sampler2D(albedo_map, map_smp), inside / world_size + 0.5, 0.0);
                macro_color.xyz = mix(macro_color.xyz, to_lin(c.xyz) * mix(0.35, 1.0, top), side);
                ao *= mix(1.0, mix(0.5, 1.0, top), side);
            }
        } else if (land == 6) {
            s = sample_ground(2.0, row, n1);
            float ridge = sin(row.x * 7.5);
            float fade = 1.0 - smoothstep(40.0, 140.0, dist);
            s.bump += vec2(-dir.y, dir.x) * cos(row.x * 7.5) * 0.45 * fade;
            s.ao *= 1.0 - 0.35 * fade * (0.5 - 0.5 * ridge);
        } else if (land == 11) {
            // twigs, bark and trampled earth between the grass
            s = blend(sample_ground(0.0, p, n1), sample_ground(1.0, p * 1.8, n1),
                smoothstep(0.30, 0.65, n1 * 0.5 + n2 * 0.5));
            s = blend(s, sample_ground(2.0, p, n1), smoothstep(0.55, 0.75, vnoise(p * 0.13) * 0.7 + n2 * 0.3));
        } else if (land == 10) {
            // broken stones on heaps, with mud between them
            surface stones = blend(sample_material(22.0, p * 0.95, 0.0), sample_material(22.0, p.yx * 0.44, 0.0),
                smoothstep(0.40, 0.60, vnoise(p * 0.5) * 0.6 + n2 * 0.4));
            float lum = dot(macro_color.xyz, vec3(0.3, 0.6, 0.1));
            // coal dust is fine, and nearly black
            float mud = max(smoothstep(0.35, 0.65, n1 * 0.6 + n2 * 0.4), smoothstep(0.030, 0.020, lum));
            s = blend(stones, sample_ground(2.0, p * 1.3, n1), mud);
            // only the structure is from the texture, the color is the one of the ore
            float k = clamp(dot(s.color, vec3(0.3, 0.6, 0.1)) / mix(0.120, 0.062, mud), 0.35, 1.7);
            s.color = macro_color.xyz * k * mix(vec3(1.0), vec3(0.86, 0.80, 0.78), mud);
        } else if (land == 9) {
            s = blend(sample_ground(0.0, p, n1), sample_road(p * 1.2, n1),
                smoothstep(0.30, 0.60, n1 * 0.7 + n2 * 0.3));
        } else {
            s = sample_ground(0.0, p, n1);
            tint = land == 1 ? vec3(0.94, 1.02, 0.92) : (land == 7 ? vec3(1.2, 1.05, 0.85) : vec3(1.0));
            if (land == 7) {
                s = blend(s, sample_ground(2.0, p, n1), 0.55 * smoothstep(0.5, 0.8, n1));
            }
        }
        s.color *= tint;
        if (litter > 0.0) {
            surface floor_s = sample_leaves(p, n1);
            // A carpet of needles below conifers and old leaves below other trees, and moss here and there. The map
            // only has the share of conifers for the forest itself.
            float conifers = land == 0 ? float(bits >> 4) / 15.0 : 0.5;
            float leaves = smoothstep(0.35, 0.65, 1.0 - conifers + 0.5 * (vnoise(p * 0.07) - 0.5));
            kind = litter < pick ? kind : (leaves < pick ? COVER_NEEDLES : COVER_LEAVES);
            // The leaves aren't the same everywhere: spots with dark earth, damp hollows, and leaves which just fell.
            float thin = leaves * smoothstep(0.48, 0.66, vnoise(p * 0.23 + 9.0) * 0.65 + n2 * 0.35);
            if (thin > 0.0) {
                surface earth = sample_ground(2.0, p * 1.7, n1);
                earth.color *= vec3(0.62, 0.55, 0.48);
                floor_s = blend(floor_s, earth, thin);
            }
            floor_s.color *= mix(vec3(1.0), vec3(0.50, 0.50, 0.55), smoothstep(0.45, 0.75, vnoise(p * 0.09 + 21.0)));
            floor_s.color *= mix(vec3(1.0), vec3(1.40, 1.25, 0.90), smoothstep(0.50, 0.80, vnoise(p * 0.14 + 40.0)));
            if (leaves < 1.0) {
                floor_s = blend(floor_s, sample_ground(27.0, p * 3.1, n1), 1.0 - leaves);
            }
            floor_s.color *= 0.7 + 0.6 * n2;
            float moss = smoothstep(0.62, 0.80, n1 * 0.40 + n2 * 0.40 + vnoise(p * 0.11 + 5.0) * 0.35);
            if (moss > 0.0) {
                // it grows over the leaves
                surface cushions = sample_material(29.0, p * 0.8, 0.0);
                cushions.color *= 0.7 + 0.6 * n2;
                floor_s = blend(floor_s, cushions, moss);
            }
            // not in the smallest spots
            kind = litter * moss < pick + 0.15 ? kind : COVER_MOSS;
            s = surface(mix(s.color, floor_s.color, litter), mix(s.bump, floor_s.bump, litter),
                mix(s.ao, floor_s.ao, litter), s.height);
        }
        // tufts of dry grass
        if (land != 10 && (land <= 2 || land >= 7)) {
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
            s.bump += vec2(-dir.y, dir.x) * cos(row.x * BED) * (land == 1 || land == 2 ? 0.03 : 0.08);
        }
        float edge = (n1 - 0.5) * 0.9 + (n2 - 0.5) * 0.5;
        float road = 1.0 - smoothstep(-0.9, 0.7, vinfo.y + edge);
        road = mix(road, smoothstep(0.12, 0.42, vdetail.x + 0.20 * edge), vdetail.y);
        // the small banks beside roads and streams are bare earth, not rock
        float line = max(1.0 - smoothstep(0.6, 1.3, vinfo.y), 1.0 - smoothstep(1.0, 1.8, vinfo.z));
        float bare = line * smoothstep(0.09, 0.26, 1.0 - n.y + 0.10 * (n2 - 0.5));
        if (bare > 0.0) {
            surface r = sample_ground(2.0, p * 1.7, n1);
            r.color *= vec3(0.80, 0.72, 0.62);
            s = blend(s, r, bare);
            kind = bare < pick ? kind : COVER_SOIL;
        }
        // Nobody mows or plows right beside a road, so high herbs grow there, in a strip which isn't regular. It's also
        // the border between a road and a field.
        float wide = 0.9 + 2.0 * vnoise(p * 0.09 + 5.0), beside = vinfo.y + 0.6 * edge;
        float verge = land >= 3 && land <= 6 ? 1.0 - smoothstep(wide - 0.1, wide + 0.3, beside) : 0.0;
        if (verge > 0.0 && road < 1.0) {
            s = blend(s, sample_ground(0.0, p, n1), verge);
            kind = verge < pick ? kind : COVER_PASTURE;
        }
        if (kind != COVER_YARD && kind != COVER_NEEDLES && kind != COVER_LEAVES && kind != COVER_MOSS && land != 10) {
            kind = min(beside - 0.15, wide - beside) < 0.4 * (pick - 0.5) ? kind : COVER_VERGE;
        }
        float between = 0.0;
        if (road > 0.0) {
            surface r = sample_road(p, n1);
            // water stays in the ruts
            float mud = smoothstep(0.72, 0.98, vdetail.x) * vdetail.y;
            r.color *= mix(1.0, 0.62, mud);
            r.bump *= 1.0 - 0.5 * mud;
            // grass between the wheel tracks
            r.color = mix(r.color, r.color * vec3(0.75, 0.85, 0.55), smoothstep(0.55, 0.75, n1 * 0.5 + n2 * 0.5));
            between = vdetail.y * smoothstep(0.34, 0.10, vdetail.x + 0.35 * (n2 - 0.5) + 0.25 * (0.5 - n1));
            if (between > 0.0) {
                r = blend(r, sample_ground(0.0, p, n1), 0.85 * between);
            }
            s = blend(s, r, road);
            kind = road < pick ? kind : (between < pick ? COVER_ROAD : COVER_PASTURE);
        }
        float shore = 1.0 - mix(smoothstep(-0.2, 0.9, vinfo.z + edge * 0.8),
            smoothstep(-0.05, 0.40, vinfo.z + edge * 0.35), vdetail.y);
        // there are no pebbles on a steep bank
        shore *= 1.0 - bare * smoothstep(-0.05, 0.10, vinfo.z);
        if (shore > 0.0) {
            // gravel and pebbles, darker where it's wet
            surface r = blend(sample_material(22.0, p * 0.61, 0.0), sample_material(22.0, p.yx * 0.27, 0.0),
                smoothstep(0.40, 0.60, vnoise(p * 0.7) * 0.6 + n2 * 0.4));
            r.color *= mix(vec3(0.85), vec3(0.42, 0.44, 0.38), smoothstep(0.4, -0.3, vinfo.z));
            s = blend(s, r, shore);
            kind = shore < pick ? kind : COVER_SHORE;
        }
        float slope = 1.0 - mix(min(n.y, macro_n.y), max(n.y, macro_n.y), line);
        float rock = (slope + 0.22 * (n1 - 0.5) + 0.08 * (n2 - 0.5)) * (1.0 - road) * (land == 10 ? 0.55 : 1.0);
        if (rock > 0.16) {
            // grass grows on the ledges between the layers
            float layer = mix(rock_layer(wp), wp.y, basalt_area(wp.xz));
            float ledge = vnoise(vec2(layer * 0.55, (wp.x - wp.z) * 0.07));
            rock = smoothstep(0.24, 0.32, rock + 0.20 * (ledge - 0.55));
            rock_bump = sample_rock(wp, n, layer, dist, s, rock);
            // nothing stays on a steep rock
            kind = rock < pick ? kind : (slope > 0.35 ? COVER_NONE : COVER_SCREE);
        }
        float grass = land <= 2 || (land >= 7 && land != 10) ? 1.0 - litter : verge;
        grass *= (1.0 - road) * (1.0 - bare) * (1.0 - clamp(shore, 0.0, 1.0)) * (1.0 - clamp(rock, 0.0, 1.0));
        soft = mix(1.0, grass, detail);
        // the wheels leave nothing in the ruts
        float rut = road * vdetail.y * smoothstep(0.40, 0.70, vdetail.x);
        // not inside of the houses, and everything is trampled down next to a road
        cover = vec4(float(kind) / 255.0, smoothstep(0.02, 0.10, feet) * (1.0 - rut),
            max(smoothstep(-1.0, 1.4, vinfo.y), between), smoothstep(0.4, -0.1, vinfo.z));
        // the color map adds large scale variation
        vec3 relative = macro_color.xyz / max(dot(macro_color.xyz, vec3(0.3, 0.6, 0.1)), 0.01);
        // from far away, a forest has the color of the trees, but its floor is brown
        color = mix(macro_color.xyz, mix(s.color, s.color * relative, land == 10 ? 0.0 : 0.25 * (1.0 - litter)),
            mix(detail * 0.75, sqrt(detail), litter));
        ao *= mix(1.0, s.ao, detail * 0.9);
        n = normalize(n + (vec3(s.bump.x, 0.0, s.bump.y) * 0.9 + rock_bump) * detail);
        ao *= mix(1.0, 0.64, smoothstep(0.25, 0.80, control.x) * detail);
    }
    if (outside <= 0.0) {
        draw_structure(color, n, ao, p, uv, bits, dist);
    }
    if (vinfo.x > 1.0) {
        // tree tops
        float a = vnoise(p * 0.11), b = vnoise(p * 0.043 + 9.0);
        float fade = 1.0 - smoothstep(3000.0, 9000.0, dist);
        ao *= mix(0.75, 0.35 + 0.85 * a, fade);
        color *= 0.75 + 0.5 * b;
        n = normalize(n + vec3(a - 0.5, 0.25, vnoise(p * 0.11 + 40.0) - 0.5) * 1.1 * fade);
    }
}
@end

@fs fs_terrain
@include_block fs_common
@include_block fs_materials
@include_block fs_rock
@include_block fs_ground
out vec4 frag_color;

void main() {
    vec3 wp = world_pos, color, n;
    float ao, feet, soft, dist = distance(wp, eye.xyz);
    vec4 cover;
    ground(color, n, ao, feet, soft, cover);
    // The feet of trees and houses. Close to the camera, the grass would be brighter than the ground.
    float open = open_sky(wp) * mix(0.55, 1.0, feet);
    open = mix(1.0, open, smoothstep(40.0, 110.0, dist));
    ao *= 0.1 + 0.9 * open;
    float shadow = sun_shadow(wp, n) * (0.5 + 0.5 * open);
    float light = ground_light(n, soft) * shadow;
    vec3 c = color * (sun_color.xyz * light + ambient_light(n) * ao);
    frag_color = finish(c, wp);
}
@end
@program terrain vs_terrain fs_terrain

// the color for blend_soil(), and what the ground consists of for clutter/
@fs fs_soil_map
@include_block fs_common
@include_block fs_materials
@include_block fs_rock
@include_block fs_ground
layout(location=0) out vec4 frag_color;
layout(location=1) out vec4 frag_cover;      // COVER_*, how much of it, size of the things on it, how wet it is

void main() {
    vec3 color, n;
    float ao, feet, soft;
    ground(color, n, ao, feet, soft, frag_cover);
    frag_color = vec4(pow(color, vec3(1.0 / 2.2)), ao);
}
@end
@program soil_map vs_terrain fs_soil_map
