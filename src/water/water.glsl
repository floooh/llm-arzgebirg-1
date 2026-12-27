// LLM maintained
@include ../render/common.glsl

@vs vs_water
@glsl_options fixup_clipspace
@include_block vs_common
in vec3 pos;
in vec4 shape;          // across, along, width, speed
in vec2 flow;
out vec3 world_pos;
out vec4 vshape;
out vec2 vflow;
void main() {
    // far away, the terrain is not detailed enough for the stream bed
    vec3 wp = pos;
    wp.y += min(distance(vs_eye.xyz, pos) * 0.0011, 2.5);
    world_pos = wp;
    vshape = shape;
    vflow = flow;
    gl_Position = to_clip(wp);
}
@end

@fs fs_water
@include_block fs_common
@include_block fs_clouds
in vec3 world_pos;
in vec4 vshape;
in vec2 vflow;
out vec4 frag_color;

// x: height, yz: slope
vec3 waves(vec2 p) {
    float e = 0.08;
    float h = vnoise(p), hx = vnoise(p + vec2(e, 0.0)), hy = vnoise(p + vec2(0.0, e));
    return vec3(h, (h - hx) / e, (h - hy) / e);
}

void main() {
    float t = eye.w, across = vshape.x, half_width = 0.5 * vshape.z, speed = vshape.w;
    float dist = distance(world_pos, eye.xyz);
    // the water is faster in the middle
    float u = across * half_width, v = vshape.y;
    vec2 p = vec2(u, v + t * speed);
    vec3 a = waves(p * vec2(1.9, 0.9)), b = waves(p * vec2(4.3, 2.4) + vec2(t * 0.35, t * speed * 0.6));
    vec3 c = waves(world_pos.xz * 1.3 + vec2(t * 0.4, -t * 0.3));
    float fade = 1.0 / (1.0 + dist * 0.035);
    float rough = 0.10 + 0.16 * speed;
    vec2 s = (a.yz * 0.5 + b.yz * 0.35 + c.yz * 0.3) * rough * fade;
    vec2 dir = normalize(vflow), side = vec2(-dir.y, dir.x);
    vec3 n = normalize(vec3(side.x * s.x - dir.x * s.y, 1.0, side.y * s.x - dir.y * s.y));
    vec3 view = normalize(world_pos - eye.xyz);
    vec3 r = reflect(view, n);
    r.y = abs(r.y);
    float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(-view, n), 0.0), 5.0);
    float shadow = sun_shadow(world_pos + vec3(0.0, 0.1, 0.0), vec3(0.0, 1.0, 0.0));
    // there are always plants and hills close to the horizon
    vec3 bank = vec3(0.028, 0.040, 0.014) * (ambient_light(vec3(0.0, 1.0, 0.0)) * 1.3 + sun_color.xyz * 0.25);
    // far away, single waves are smaller than a pixel, and bright clouds would flicker
    float detail = smoothstep(90.0, 25.0, dist);
    vec3 sky = mix(mix(sky_color(r), air.xyz, 0.4), detail > 0.0 ? sky_with_clouds(r) : vec3(0.0), detail);
    vec3 mirror = mix(bank, sky, smoothstep(0.10, 0.42, r.y + 0.12 * (a.x - 0.5)));
    float depth = (0.28 + 0.09 * half_width) * max(1.0 - across * across, 0.0);
    float murky = 1.0 - exp(-depth * 3.2 / max(-view.y, 0.12));
    vec3 light = sun_color.xyz * shadow * max(sun_dir.y, 0.0) + ambient_light(vec3(0.0, 1.0, 0.0));
    vec3 body = vec3(0.030, 0.034, 0.016) * light;
    float glint = pow(max(dot(r, sun_dir.xyz), 0.0), 260.0) * 2.5;
    vec3 color = mix(body, mirror, fresnel);
    color += sun_color.xyz * glint * shadow * fresnel * 4.0;
    // foam in fast water and at the banks
    float f = a.x * 0.6 + b.x * 0.4 + 0.18 * smoothstep(0.75, 1.0, abs(across)) + 0.28 * (speed - 0.7);
    float foam = smoothstep(0.78, 1.0, f) * 0.6 / (1.0 + dist * 0.01);
    color = mix(color, light * 0.55, foam);
    float alpha = clamp(max(max(murky, fresnel), foam), 0.0, 1.0);
    alpha *= smoothstep(1.0 + 0.5 / half_width, 1.0, abs(across));
    alpha = mix(alpha, 1.0, smoothstep(60.0, 250.0, dist));
    frag_color = vec4(finish(color, world_pos).xyz, alpha);
}
@end
@program water vs_water fs_water
