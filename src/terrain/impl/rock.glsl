// LLM maintained
// The material of steep rock, for the ground and for the large rocks. Needs fs_common and fs_materials.
@block fs_rock
struct surface { vec3 color; vec2 bump; float ao; float height; };

surface sample_material(float layer, vec2 uv, float mip_bias) {
    vec4 c = texture(sampler2DArray(material_color, repeat_smp), vec3(uv, layer), mip_bias);
    vec4 n = texture(sampler2DArray(material_normal, repeat_smp), vec3(uv, layer), mip_bias);
    return surface(to_lin(c.xyz), n.xy * 2.0 - 1.0, n.z, c.w);
}

surface blend(surface a, surface b, float t) {
    // the higher parts of the new material appear first
    float k = clamp(t * 2.0 - 1.0 + (b.height - a.height * 0.5) * 2.0 * t * (1.0 - t) * 2.0 + t * (1.0 - t), 0.0, 1.0);
    k = t <= 0.0 ? 0.0 : (t >= 1.0 ? 1.0 : k);
    return surface(mix(a.color, b.color, k), mix(a.bump, b.bump, k), mix(a.ao, b.ao, k), mix(a.height, b.height, k));
}

// The layers of the rock are tilted, rock_layers() in procgen/impl/rock.c has the same direction.
float rock_layer(vec3 wp) {
    return wp.y + 0.35 * wp.x + 0.25 * wp.z;
}

// The Scheibenberg is made of basalt, basalt_area() in world/impl/crags.c has the same numbers.
float basalt_area(vec2 xz) {
    return 1.0 - smoothstep(290.0, 330.0, distance(xz, vec2(5075.0, -400.0)));
}

// Old rock is dark grey. Where slabs broke off later, it has the color of the gneiss: brown with some red. Large areas
// are mostly one or the other, and the border between them follows the layers and the joints.
vec3 tint_rock(vec3 c, vec3 wp, float layer) {
    float along = wp.x - wp.z;
    float area = vnoise(wp.xz * 0.007 + 5.0);
    float slab = vnoise(vec2(layer * 0.23, along * 0.11));
    float small = vnoise(vec2(layer * 1.3, along * 0.45 + 17.0));
    float red = smoothstep(0.50, 0.58, 0.50 * area + 0.38 * slab + 0.16 * small);
    c *= mix(vec3(0.84, 0.86, 0.90), vec3(1.17, 1.03, 0.94), red);
    // spots of yellow lichen, in some places
    float spots = vnoise(vec2(along, layer) * 7.0) * 0.6 + vnoise(vec2(along, layer) * 19.0) * 0.4;
    float place = vnoise(vec2(along * 0.4, layer * 0.5) + 40.0);
    float lichen = smoothstep(0.56, 0.72, spots) * smoothstep(0.60, 0.90, place);
    return c * mix(vec3(1.0), vec3(1.45, 1.50, 1.05), lichen);
}

// Steep rock from two sides and in two sizes, returns the relief as a change of the normal. With LOW_QUALITY, it has
// only one size.
vec3 sample_rock(vec3 wp, vec3 n, float layer, float dist, inout surface s, float t) {
    float k = smoothstep(0.35, 0.65, abs(n.z) / (abs(n.x) + abs(n.z) + 0.001));
    vec2 ux = vec2(wp.z, layer), uz = vec2(wp.x, layer);
    surface ax = sample_material(4.0, ux * 0.37, 0.0), az = sample_material(4.0, uz * 0.37, 0.0);
    surface r;
    // Soil and moss fill the joints where it isn't steep. With the full relief, each of them is a black line in the
    // grass as soon as the sun is low.
    float steep = smoothstep(0.76, 0.58, n.y), relief = mix(0.25, 1.0, steep);
#ifdef LOW_QUALITY
    vec2 bump_x = relief * ax.bump, bump_z = relief * az.bump;
    r.color = mix(ax.color, az.color, k);
    r.ao = mix(ax.ao, az.ao, k);
#else
    surface bx = sample_material(4.0, ux * 0.071 + 0.3, 0.0), bz = sample_material(4.0, uz * 0.071 + 0.3, 0.0);
    vec3 big = mix(bx.color, bz.color, k);
    // the large one is blurry from close up
    float far = (0.3 + 0.7 * smoothstep(2.0, 18.0, dist)) * (0.3 + 0.7 * steep);
    vec2 bump_x = relief * (ax.bump + 1.3 * far * bx.bump), bump_z = relief * (az.bump + 1.3 * far * bz.bump);
    r.color = mix(ax.color, az.color, k) * mix(0.8, 0.3 + 12.0 * dot(big, vec3(0.3, 0.6, 0.1)), far);
    r.ao = mix(ax.ao, az.ao, k) * mix(1.0, mix(bx.ao, bz.ao, k), far);
#endif
    r.color = tint_rock(r.color, wp, layer);
    r.height = mix(ax.height, az.height, k);
    r.bump = vec2(0.0);
    // moss on everything which isn't vertical
    float up = n.y + 0.5 * mix(bump_x.y, bump_z.y, k);
    float moss = smoothstep(0.65, 1.05, up + 0.5 * (vnoise(wp.xz * 0.9 + wp.y) - 0.5));
    r.color = mix(r.color, vec3(0.028, 0.036, 0.012), 0.8 * moss);
    s = blend(s, r, t);
    return t * mix(vec3(0.0, bump_x.y, bump_x.x), vec3(bump_z, 0.0), k);
}
@end
