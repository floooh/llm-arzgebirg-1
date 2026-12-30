// LLM maintained
// Stars, planets and meteors. They are drawn over the sky, before everything which hides them.
@include ../../render/common.glsl
@include ../sky.glsl

@block star_light
// How much brighter a pixel gets with this light in front of the sky. The scene isn't stored with linear values, so
// the color of the sky must be known.
vec4 add_light(vec3 d, vec3 light) {
    vec4 sky = sky_with_clouds(d);
    vec3 behind = apply_sky_air(sky.xyz, d), c = apply_sky_air(sky.xyz + light * sky.w * sky.w, d);
    c = hdr_encode(c * sun_color.w) - hdr_encode(behind * sun_color.w);
    return vec4(c, 1.0);
}
@end

@vs vs_star
@glsl_options fixup_clipspace
@include_block vs_common
layout(binding=2) uniform vs_star_params {
    vec4 equator[3];    // see ephemeris.h
    vec4 moon;          // w: cosine of its radius
    vec4 pixel;         // xy: size of a pixel, z: size of a star in pixels, w: light of a star with magnitude 0
    vec4 limits;        // x: magnitude of the faintest visible star
};
in vec4 star;           // see tools/sky.py
out vec2 pos;           // from the center, in sizes of a star
out vec3 dir;
out vec3 light;

void main() {
    float ra = star.x * 6.2831853, dec = (star.y - 0.5) * 3.14159265;
    float mag = star.z * 12.0 - 5.0, bv = star.w * 5.0 - 0.5;
    vec3 e = vec3(cos(dec) * cos(ra), cos(dec) * sin(ra), sin(dec));
    dir = equator[0].xyz * e.x + equator[1].xyz * e.y + equator[2].xyz * e.z;
    vec4 center = view_proj * vec4(dir, 1.0);
    bool is_planet = bv > 2.25;
    bv = is_planet ? bv - 2.5 : bv;
    // The air takes away light, close to the horizon up to 3 magnitudes, and more of the blue. The magnitudes in the
    // catalog are without this, but the best place is still above the head.
    float up = max(dir.y, 0.0);
    float way = 1.0 / (up + 0.15 * pow(3.9 + 57.3 * asin(up), -1.25)) - 1.0;
    way = min(way, 14.0);
    mag += 0.21 * way;
    // stars twinkle, but planets are not just points
    float t = vs_eye.w, seed = float(gl_InstanceIndex) * 2.399;
    float wave = sin(t * 7.3 + seed) * sin(t * 11.9 + seed * 1.7) + 0.6 * sin(t * 17.1 + seed * 2.3);
    float amount = (is_planet ? 0.06 : 0.22) * (0.35 + min(way * 0.3, 1.3));
    float flux = pixel.w * pow(10.0, -0.4 * mag) * max(1.0 + amount * wave, 0.1);
    flux *= smoothstep(limits.x + 0.5, limits.x - 0.7, mag);
    // from blue over white to orange, faint stars have no color for the eye
    vec3 color = mix(vec3(0.66, 0.80, 1.18), vec3(1.0, 0.98, 0.95), smoothstep(-0.3, 0.45, bv));
    color = mix(color, vec3(1.22, 0.88, 0.55), smoothstep(0.45, 1.65, bv));
    color = mix(color, vec3(1.0), smoothstep(1.5, 4.5, mag) * 0.75);
    // Mars is so bright that it would look white, only with a much stronger color it's still a bit red
    color = is_planet && bv > 1.2 ? vec3(1.25, 0.26, 0.08) : color;
    light = flux * color * exp(-way * vec3(0.0, 0.02, 0.06));
    // The picture of each star has the same shape. Bright ones only look larger, because more of it is visible.
    float radius = sqrt(2.0 * log(max(flux / 0.004, 1.0)));
    bool visible = center.w > 0.0 && dir.y > -0.02 && radius > 0.0 && dot(dir, moon.xyz) < moon.w;
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    pos = corner * (radius + 0.5);
    gl_Position = visible ? vec4(center.xy + pos * pixel.z * pixel.xy * center.w, center.ww) : vec4(2.0, 2.0, 0.0, 1.0);
}
@end

@fs fs_star
@include_block fs_common
@include_block fs_clouds
@include_block star_light
in vec2 pos;
in vec3 dir;
in vec3 light;
out vec4 frag_color;
void main() {
    frag_color = add_light(normalize(dir), light * exp(-0.5 * dot(pos, pos)));
}
@end
@program star vs_star fs_star

@vs vs_meteor
@glsl_options fixup_clipspace
@include_block vs_common
layout(binding=2) uniform vs_meteor_params {
    vec4 tail;          // xyz: direction, w: half of the width
    vec4 head;          // w: light
};
out vec2 pos;           // x: 0 at the tail, 1 at the head, y: -1 to 1 across
out vec3 dir;
out float light;
void main() {
    pos = vec2(gl_VertexIndex & 1, float(gl_VertexIndex >> 1) * 2.0 - 1.0);
    vec3 side = normalize(cross(head.xyz, tail.xyz));
    dir = mix(tail.xyz, head.xyz, pos.x) + side * pos.y * tail.w;
    light = head.w;
    gl_Position = (view_proj * vec4(dir, 1.0)).xyww;
}
@end

@fs fs_meteor
@include_block fs_common
@include_block fs_clouds
@include_block star_light
in vec2 pos;
in vec3 dir;
in float light;
out vec4 frag_color;
void main() {
    // thin at the end, and the head is a point
    float width = mix(0.12, 0.45, pos.x);
    float across = exp(-0.5 * pos.y * pos.y / (width * width)) - 0.06;
    float along = pos.x * pos.x * smoothstep(1.0, 0.985, pos.x);
    vec3 color = mix(vec3(0.62, 1.0, 0.80), vec3(1.0, 0.96, 0.88), pos.x);
    frag_color = add_light(normalize(dir), color * light * max(across, 0.0) * along);
}
@end
@program meteor vs_meteor fs_meteor
