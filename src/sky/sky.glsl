// LLM maintained
// The sky with the clouds, for shaders which include ../render/common.glsl.

@block cloud_dome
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

// the sky with the clouds, only for shaders which don't use the material textures
@block fs_clouds
@include_block cloud_dome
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
    // From above, there's more light from the sky. It's nearly grey, because it's scattered many times.
    vec3 cloud = sun_color.xyz * hdr_decode(vec3(v.x)).x
        + mix(air.xyz, vec3(dot(air.xyz, vec3(0.25, 0.65, 0.10))), 0.85) * v.y * 0.72;
    // the same haze as everywhere
    vec3 haze = exp(-dist * vec3(0.62, 0.85, 1.25) * 0.000022);
    return vec4(c * v.z + mix(c * (1.0 - v.z), cloud, haze), v.z);
}
@end
