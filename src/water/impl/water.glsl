// LLM maintained
@include ../../render/common.glsl
@include ../../sky/sky.glsl

@block water_vertex
@include_block vs_common
@include_block vs_meshes
// water_vertex_t in water.c
#if COMPUTE
struct water_item_t { float values[10]; };
layout(binding=17) readonly buffer water_verts_ssbo { water_item_t water_verts[]; };
vec3 pos;
vec4 shape;
vec3 flow;
void load_vertex() {
    uint i = mesh_vertex();
    pos = vec3(water_verts[i].values[0], water_verts[i].values[1], water_verts[i].values[2]);
    shape = vec4(water_verts[i].values[3], water_verts[i].values[4], water_verts[i].values[5],
                 water_verts[i].values[6]);
    flow = vec3(water_verts[i].values[7], water_verts[i].values[8], water_verts[i].values[9]);
}
#else
layout(location=0) in vec3 pos;
layout(location=1) in vec4 shape;   // across, along, width, speed
layout(location=2) in vec3 flow;    // direction, depth
void load_vertex() { }
#endif
VARYING vec3 world_pos;
VARYING vec4 vshape;
VARYING vec3 vflow;
void main() {
    load_vertex();
    // far away, the terrain is not detailed enough for the stream bed
    vec3 wp = pos;
    wp.y += min(distance(vs_eye.xyz, pos) * 0.0011, 2.5);
    world_pos = wp;
    vshape = shape;
    vflow = flow;
    gl_Position = to_clip(wp);
}
@end
@vs vs_water
@glsl_options fixup_clipspace
@include_block water_vertex
@end
@vs vs_water_debug
@glsl_options fixup_clipspace
#define DEBUG_VIEW
@include_block water_vertex
@end

@fs fs_water
@include_block fs_common
@include_block fs_clouds
in vec3 world_pos;
in vec4 vshape;
in vec3 vflow;
out vec4 frag_color;

// x: height, yz: slope
vec3 waves(vec2 p) {
    float e = 0.08;
    float h = vnoise(p), hx = vnoise(p + vec2(e, 0.0)), hy = vnoise(p + vec2(0.0, e));
    return vec3(h, (h - hx) / e, (h - hy) / e);
}

// a few sizes of waves, 'fade' removes the ones which are smaller than a pixel
vec2 ripples(vec2 p, float t, float dist) {
    vec2 s = waves(p * vec2(1.5, 0.7)).yz * 0.30;
    s += waves(p * vec2(3.7, 1.9) + vec2(t * 0.35, t * 0.4)).yz * 0.30 / (1.0 + dist * 0.03);
    float fine = smoothstep(45.0, 12.0, dist);
    if (fine > 0.0) {
        s += waves(p * vec2(9.0, 5.0) + vec2(-t * 0.8, t * 0.9)).yz * 0.34 * fine;
        fine *= smoothstep(22.0, 6.0, dist);
        s += waves(p * vec2(19.0, 12.0) + vec2(t * 1.1, t * 1.6)).yz * 0.26 * fine;
    }
    return s;
}

void main() {
    float t = eye.w, across = vshape.x, half_width = 0.5 * vshape.z, speed = vshape.w, depth = max(vflow.z, 0.0);
    float dist = distance(world_pos, eye.xyz);
    // 'v' is a time multiplied with SPEED_REF in water.c, so everything moves with the speed of the water
    float u = across * half_width, v = vshape.y;
    vec2 p = vec2(u, v + t * 1.2);
    float rapid = smoothstep(0.9, 2.2, speed);
    float shallow = smoothstep(0.30, 0.05, depth) * smoothstep(60.0, 40.0, dist);
    float rough = (0.06 + 0.10 * speed) * (1.0 + 0.9 * shallow) / (1.0 + dist * 0.02);
    vec2 s = ripples(p, t, dist) * rough;
    // waves which stay behind the stones at the ground of a fast river
    float river = smoothstep(1.5, 5.0, half_width) * rapid;
    if (river > 0.0) {
        s += waves(vec2(u * 0.55, v * 0.95) + 0.12 * sin(t * vec2(1.7, 2.3))).yz * 0.20 * river / (1.0 + dist * 0.01);
    }
    vec2 dir = normalize(vflow.xy), side = vec2(-dir.y, dir.x);
    vec3 n = normalize(vec3(side.x * s.x - dir.x * s.y, 1.0, side.y * s.x - dir.y * s.y));
    vec3 view = normalize(world_pos - eye.xyz);
    vec3 r = reflect(view, n);
    r.y = abs(r.y);
    float fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(-view, n), 0.0), 5.0);
    float shadow = sun_shadow(world_pos + vec3(0.0, 0.1, 0.0), vec3(0.0, 1.0, 0.0));
    // there are always plants and hills close to the horizon
    vec3 up_light = ambient_light(vec3(0.0, 1.0, 0.0));
    vec3 bank = vec3(0.028, 0.036, 0.016) * (up_light * 1.3 + sun_color.xyz * 0.25);
    // far away, single waves are smaller than a pixel, and bright clouds would flicker
    float detail = smoothstep(90.0, 25.0, dist);
    // the waves would turn the bright borders of clouds into thin lines, so their brightness is limited
    vec3 clouds = detail > 0.0 ? min(sky_with_clouds(r).xyz, air.xyz * 2.0) : vec3(0.0);
    vec3 sky = mix(mix(sky_color(r), air.xyz, 0.4), clouds, detail * 0.55);
    if (fog.x > 0.0) {
        sky = mix(fog_color(r, shadow), sky, exp(-fog.x * fog_above(world_pos.y) / max(r.y, 0.05)));
    }
    // trees at the banks hide the sky of a narrow stream
    float open = mix(0.55, 0.30, smoothstep(1.0, 4.0, half_width));
    float up = r.y + 0.25 * (vnoise(world_pos.xz * 0.23) - 0.5);
    vec3 mirror = mix(bank, sky, smoothstep(open - 0.28, open + 0.28, up));
    // brown from the moors, but clear
    float murky = 1.0 - exp(-depth * 1.9 / max(-view.y, 0.22));
    vec3 light = sun_color.xyz * shadow * max(sun_dir.y, 0.0) + up_light;
    vec3 body = vec3(0.020, 0.019, 0.010) * light;
    float glint = pow(max(dot(r, sun_dir.xyz), 0.0), 260.0) * 2.5;
    // premultiplied: the light from the surface doesn't get weaker when the water is clear
    vec3 color = body * murky * (1.0 - fresnel) + mirror * fresnel;
    color += sun_color.xyz * glint * shadow * fresnel * 4.0;
    float alpha = 1.0 - (1.0 - murky) * (1.0 - fresnel);
    // foam in fast and shallow water, the turbulence tears its stripes apart
    vec2 q = p + 0.30 * vec2(vnoise(p * vec2(1.9, 1.5)), vnoise(p * vec2(2.3, 1.7) + 9.0));
    float f = vnoise(q * vec2(4.6, 1.9)) * 0.40 + vnoise(q * vec2(13.0, 7.0) + t * 0.6) * 0.33;
    f += vnoise(q * vec2(33.0, 21.0) - t * 1.3) * 0.27;
    float fast = 0.17 * rapid + 0.10 * shallow;
    // not everywhere
    fast *= smoothstep(0.25, 0.65, vnoise(p * vec2(0.9, 0.0) + vec2(0.0, v * 0.45)));
    fast += 0.16 * river * smoothstep(0.45, 0.75, vnoise(vec2(u * 0.35, v * 0.22)));
    float foam = smoothstep(0.74, 0.98, f + fast) * 0.50 / (1.0 + dist * 0.012);
    color = mix(color, light * 0.30, foam);
    alpha = mix(alpha, 1.0, foam);
    // the shore: the real depth close to the camera, the width of the stream further away
    float edge = mix(smoothstep(1.0 + 0.5 / half_width, 1.0, abs(across)), smoothstep(0.0, 0.035, vflow.z),
        smoothstep(70.0, 50.0, dist));
    float solid = smoothstep(60.0, 250.0, dist);
    color += body * (1.0 - alpha) * solid;
    alpha = mix(alpha, 1.0, solid);
    // finish() adds the haze to the color of a solid surface
    vec3 res = finish(color / max(alpha, 0.001), world_pos).xyz;
    frag_color = vec4(res, alpha * edge);
}
@end
@program water vs_water fs_water

//=== debug view ===============================================================
@fs fs_debug
@include_block fs_common
@include_block fs_debug_view
@end
@program water_debug vs_water_debug fs_debug
