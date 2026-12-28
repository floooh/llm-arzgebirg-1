// LLM maintained
// sky and meshes
@include common.glsl

@vs vs_sky
@glsl_options fixup_clipspace
out vec2 ndc;
void main() {
    ndc = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 1.0, 1.0);
}
@end

@fs fs_sky
@include_block fs_common
@include_block fs_clouds
layout(binding=2) uniform sky_params {
    vec4 cam_right;     // scaled by tan(fov/2) * aspect
    vec4 cam_up;        // scaled by tan(fov/2)
    vec4 cam_fwd;
    vec4 sun;           // the real direction, w: 1 if the light comes from the sun, 0 for the moon
    vec4 moon;          // w: sine of its radius
    vec4 moon_north;    // w: brightness
    vec4 galaxy[3];     // rows of the matrix to galactic coordinates, w of the first: brightness of the Milky Way
};
in vec2 ndc;
out vec4 frag_color;

// The dark spots of the moon, seen from the northern half of the earth. xy: position, z: size, w: how dark
const vec4 maria[11] = vec4[](
    vec4(-0.26, 0.54, 0.30, 0.9), vec4(0.29, 0.46, 0.19, 1.0), vec4(0.50, 0.14, 0.24, 1.0),
    vec4(0.82, 0.29, 0.11, 1.0), vec4(-0.68, 0.30, 0.32, 0.9), vec4(-0.52, 0.00, 0.26, 0.8),
    vec4(-0.58, -0.41, 0.12, 1.0), vec4(-0.25, -0.34, 0.20, 0.8), vec4(0.76, -0.12, 0.17, 0.8),
    vec4(0.55, -0.27, 0.10, 0.8), vec4(0.02, 0.02, 0.12, 0.5)
);

vec3 moon_disc(vec3 d) {
    vec3 west = cross(moon.xyz, moon_north.xyz);
    vec2 p = vec2(dot(d, west), dot(d, moon_north.xyz)) / moon.w;
    float r = length(p);
    if (dot(d, moon.xyz) < 0.0 || r > 1.1) {
        return vec3(0.0);
    }
    float edge = fwidth(r);
    vec3 n = p.x * west + p.y * moon_north.xyz - moon.xyz * sqrt(max(1.0 - r * r, 0.0));
    // dust reflects most light back to where it comes from, so a full moon has the same brightness everywhere
    float lit = smoothstep(-0.02, 0.22, dot(n, sun.xyz));
    float dark = 0.0;
    for (int i = 0; i < 11; i++) {
        vec4 m = maria[i];
        dark = max(dark, m.w * smoothstep(1.25, 0.55, length((p - m.xy) / m.z)));
    }
    float crater = smoothstep(0.16, 0.0, length(p - vec2(-0.13, -0.68)));
    float bright = (1.0 - 0.62 * dark) * (0.92 + 0.12 * vnoise(p * 9.0)) + 0.25 * crater;
    // the other part gets light from the earth
    return vec3(1.0, 0.95, 0.85) * bright * (lit + 0.006) * smoothstep(1.0 + 0.5 * edge, 1.0 - 0.5 * edge, r);
}

// How much light, 1 is the brightest cloud of stars. The numbers are from a map of the real stars, but the details
// are only noise.
float milky_way(vec3 g) {
    vec2 dir = g.xy / max(length(g.xy), 0.001);
    float b = g.z;
    if (abs(b) > 0.6) {
        return 0.0;
    }
    // a ring, so that there's no seam
    vec2 p = dir * (1.0 + b);
    vec2 r = vec2(p.x * 0.8 - p.y * 0.6, p.x * 0.6 + p.y * 0.8);
    float a = vnoise(p * 7.0 + 3.0), fine = vnoise(r * 17.0), small = 0.5 * (vnoise(p * 41.0) + vnoise(r * 63.0));
    float cloud = 0.5 * a + 0.32 * fine + 0.18 * small;
    // brighter to the center of the galaxy
    float center = smoothstep(-0.9, 1.0, dir.x);
    float band = mix(0.16, 0.62, center * center) * exp(-pow(abs(b + 0.02) / 0.17, 1.35));
    band *= 0.15 + 1.9 * cloud * cloud + 0.25 * small;
    // the clouds of stars in Sagittarius, Scutum and Cygnus
    band += 0.75 * exp(-dot(vec2(dir.y / 0.24, (b + 0.06) / 0.10), vec2(dir.y / 0.24, (b + 0.06) / 0.10)))
        * step(0.0, dir.x) * (0.45 + 0.7 * fine + 0.4 * small);
    vec2 q = vec2(1.0 - dot(dir, vec2(0.89, 0.45)), b + 0.045) / vec2(0.013, 0.05);
    band += 0.25 * exp(-q.x - q.y * q.y);
    q = vec2(1.0 - dot(dir, vec2(0.23, 0.97)), b - 0.03) / vec2(0.02, 0.06);
    band += 0.18 * exp(-q.x - q.y * q.y);
    // the dark lane which divides it between Cygnus and the center, and smaller clouds of dust everywhere
    float lane = 0.045 + 0.07 * (a - 0.5) + 0.05 * (fine - 0.5);
    float rift = smoothstep(0.075, 0.015, abs(b - lane)) * smoothstep(-0.15, 0.45, dir.x + 0.3 * dir.y);
    float dust = smoothstep(0.52, 0.80, vnoise(p * 11.0 + 21.0)) * smoothstep(0.14, 0.03, abs(b - 0.02));
    return band * (1.0 - 0.80 * rift) * (1.0 - 0.6 * dust);
}

void main() {
    vec3 d = normalize(cam_fwd.xyz + cam_right.xyz * ndc.x + cam_up.xyz * ndc.y);
    bool is_sun = sun.w > 0.5;
    float s = max(dot(d, is_sun ? sun_dir.xyz : moon.xyz), 0.0);
    vec3 c = sky_with_clouds(d);
    // clouds hide the sun, this is only the size of its picture
    float open = textureLod(sampler2D(cloud_dome_b, clamp_smp), dome_uv(d), 0.0).z;
    float disc = (is_sun ? smoothstep(0.99985, 0.99993, s) * 14.0 : 0.0) + 0.6 * pow(s, 700.0) + 0.12 * pow(s, 60.0);
    vec3 light = sun_color.xyz * disc;
    // the air takes away light, and more of the blue
    vec3 haze = exp(-0.20 / (max(d.y, 0.0) + 0.06) * vec3(0.5, 0.8, 1.3));
    light += moon_disc(d) * moon_north.w * haze;
    if (galaxy[0].w > 0.0 && d.y > 0.0) {
        vec3 g = vec3(dot(galaxy[0].xyz, d), dot(galaxy[1].xyz, d), dot(galaxy[2].xyz, d));
        light += vec3(0.80, 0.92, 1.15) * milky_way(g) * galaxy[0].w * haze.y;
    }
    c += light * open * open;
    frag_color = vec4(hdr_encode(c * sun_color.w), 1.0);
}
@end
@program sky vs_sky fs_sky

//=== meshes in world space, see procgen/mesh.h ================================
@vs vs_mesh
@glsl_options fixup_clipspace
@include_block vs_common
in vec3 pos;
in vec4 normal;
in vec2 texcoord;
in vec4 color0;
out vec3 world_pos;
out vec3 vnormal;
out vec2 uv;
out vec3 tint;
out float layer;
void main() {
    vec3 wp = pos + wind_offset(pos, max(normal.w, 0.0) * 0.1);
    world_pos = wp;
    vnormal = normal.xyz;
    uv = texcoord;
    tint = color0.xyz * 2.0;
    layer = color0.w * 255.0;
    gl_Position = to_clip(wp);
}
@end

@fs fs_mesh
@include_block fs_common
@include_block fs_materials
@include_block fs_soil
in vec3 world_pos;
in vec3 vnormal;
in vec2 uv;
in vec3 tint;
in float layer;
out vec4 frag_color;

void main() {
    vec3 n = normalize(vnormal);
    vec3 color;
    float ao = 1.0;
    vec3 emit = vec3(0.0);
    int l = int(layer + 0.5);
    vec2 t = uv / 2.5;
    vec4 mc = texture(sampler2DArray(material_color, repeat_smp), vec3(t, min(float(l), 25.0)));
    vec4 mn = texture(sampler2DArray(material_normal, repeat_smp), vec3(t, min(float(l), 25.0)));
    vec3 dp1 = dFdx(world_pos), dp2 = dFdy(world_pos);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    // the numbers of MESH_WINDOW and MESH_PLAIN are above all materials
    if (l < 253) {
        // tangent frame from the derivatives
        vec3 p1 = cross(dp2, n), p2 = cross(n, dp1);
        vec3 tx = p1 * duv1.x + p2 * duv2.x, ty = p1 * duv1.y + p2 * duv2.y;
        float inv = inversesqrt(max(max(dot(tx, tx), dot(ty, ty)), 1e-12));
        vec2 b = mn.xy * 2.0 - 1.0;
        n = normalize(n + (tx * b.x + ty * b.y) * inv * 0.9);
        ao = mn.z;
        color = to_lin(mc.xyz) * tint;
        // dirt and moisture close to large flat areas
        color *= 0.82 + 0.36 * vnoise(world_pos.xz * 0.6 + world_pos.y * 0.7);
    } else {
        color = tint * tint * 0.25;
        if (l == 253) {
            // windows, some of them are lit in the evening
            float on = step(0.55, hash21(floor(world_pos.xz * 0.5)));
            emit = vec3(1.0, 0.52, 0.18) * 1.1 * ambient.w * on;
        }
    }
    blend_soil(world_pos, color, n, ao);
    float shadow = sun_shadow(world_pos, normalize(vnormal));
    float light = max(dot(n, sun_dir.xyz), 0.0) * shadow;
    vec3 c = color * (sun_color.xyz * light + ambient_light(n) * ao) + emit;
    frag_color = finish(c, world_pos);
}
@end
@program mesh vs_mesh fs_mesh

@vs vs_mesh_shadow
@glsl_options fixup_clipspace
@include_block vs_common
in vec3 pos;
void main() {
    gl_Position = to_clip(pos);
}
@end
@fs fs_mesh_shadow
void main() { }
@end
@program mesh_shadow vs_mesh_shadow fs_mesh_shadow
