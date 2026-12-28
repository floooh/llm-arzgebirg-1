// LLM maintained
// The hiking map. Positions are pixels from the upper left corner of the screen.
@ctype vec4 vec4_t
@ctype vec2 vec2_t

// a sheet of paper with a shadow, forest, contour lines and relief
@vs vs_sheet
layout(binding=0) uniform vs_sheet_params {
    vec4 rect;              // with the shadow: left, top, right, bottom
    vec4 vs_screen;         // xy: size
};
out vec2 pos;
void main() {
    pos = mix(rect.xy, rect.zw, vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1));
    gl_Position = vec4(pos.x / vs_screen.x * 2.0 - 1.0, 1.0 - pos.y / vs_screen.y * 2.0, 0.5, 1.0);
}
@end
@fs fs_sheet
layout(binding=1) uniform fs_sheet_params {
    vec4 area;              // of the paper: left, top, right, bottom
    vec4 transform;         // xy: center in the world, z: pixels per meter, w: size of the user interface
    vec4 world;             // x: half of the size, y: mipmap level
    vec4 player;            // xy: position on the screen, z: yaw, w: half of the view angle
    vec4 steps;             // of the contour lines in meters, w: how visible the smallest step is
};
layout(binding=0) uniform texture2D heights_map;
layout(binding=1) uniform texture2D land_map;
layout(binding=0) uniform sampler map_smp;
in vec2 pos;
out vec4 frag_color;

// Cubic B-spline, bilinear filtering would show the pixels as corners in the lines. It's not enough to filter 4 samples
// at the right positions: GPUs do this with 8 bits, and the relief would be full of noise.
void spline_weights(vec2 f, out vec2 w[4], out vec2 d[4]) {
    vec2 g = 1.0 - f;
    w[0] = g * g * g / 6.0;
    w[1] = 2.0 / 3.0 - 0.5 * f * f * (2.0 - f);
    w[2] = 2.0 / 3.0 - 0.5 * g * g * (2.0 - g);
    w[3] = f * f * f / 6.0;
    d[0] = -0.5 * g * g;
    d[1] = f * (1.5 * f - 2.0);
    d[2] = g * (2.0 - 1.5 * g);
    d[3] = 0.5 * f * f;
}

// x: height, yz: slope to the right and downwards
vec3 height_level(vec2 uv, int level) {
    ivec2 size = textureSize(sampler2D(heights_map, map_smp), level);
    vec2 p = uv * vec2(size) - 0.5;
    vec2 base = floor(p);
    vec2 w[4];
    vec2 d[4];
    spline_weights(p - base, w, d);
    vec3 res = vec3(0.0);
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            ivec2 pos = clamp(ivec2(base) + ivec2(x - 1, y - 1), ivec2(0), size - 1);
            float h = dot(texelFetch(sampler2D(heights_map, map_smp), pos, level).xy, vec2(1.0));
            res += h * vec3(w[x].x * w[y].y, d[x].x * w[y].y, w[x].x * d[y].y);
        }
    }
    // from pixels of the texture to meters
    return res * vec3(1.0, vec2(size) / (2.0 * world.x));
}

vec3 height_smooth(vec2 uv, float level) {
    vec3 h = height_level(uv, int(level));
    return fract(level) > 0.0 ? mix(h, height_level(uv, int(level) + 1), fract(level)) : h;
}

vec4 land_smooth(vec2 uv, float level) {
    vec2 size = vec2(textureSize(sampler2D(land_map, map_smp), int(level)));
    vec2 p = uv * size - 0.5;
    vec2 base = floor(p);
    vec2 w[4];
    vec2 d[4];
    spline_weights(p - base, w, d);
    vec2 s = w[0] + w[1];
    vec2 lo = (base - 0.5 + w[1] / s) / size;
    vec2 hi = (base + 1.5 + w[3] / (w[2] + w[3])) / size;
    vec4 a = textureLod(sampler2D(land_map, map_smp), lo, level);
    vec4 b = textureLod(sampler2D(land_map, map_smp), vec2(hi.x, lo.y), level);
    vec4 c = textureLod(sampler2D(land_map, map_smp), vec2(lo.x, hi.y), level);
    vec4 e = textureLod(sampler2D(land_map, map_smp), hi, level);
    return mix(mix(e, c, s.x), mix(b, a, s.x), s.y);
}

// 1 where the value is above 0.5, with a smooth edge
float cover(float x, float pixel) {
    return smoothstep(0.5 - pixel, 0.5 + pixel, x);
}

// 'slope' is the change of the height in one pixel
float contour(float height, float slope, float interval, float width) {
    float dist = abs(fract(height / interval - 0.5) - 0.5) * interval / slope;
    return clamp(0.5 * width + 0.5 - dist, 0.0, 1.0) * smoothstep(2.5, 5.0, interval / slope);
}

void main() {
    float scale = transform.w;
    vec2 size = 0.5 * (area.zw - area.xy);
    vec2 center = 0.5 * (area.zw + area.xy);
    vec2 outside = abs(pos - center) - size;
    if (max(outside.x, outside.y) > 0.0) {
        float dist = length(max(outside, 0.0)) / scale;
        frag_color = vec4(0.0, 0.0, 0.0, 0.45 * exp(-dist * 0.28));
        return;
    }
    vec2 p = transform.xy + (pos - center) / transform.z;
    vec2 uv = p / (2.0 * world.x) + 0.5;
    vec3 ground = height_smooth(uv, world.y);
    float height = ground.x;
    float slope = max(length(ground.yz) / transform.z, 1e-4);
    vec4 land = land_smooth(uv, world.y);

    vec3 c = vec3(0.985, 0.966, 0.900);
    c = mix(c, vec3(0.972, 0.932, 0.775), 0.85 * land.y);
    c = mix(c, vec3(0.930, 0.868, 0.770), 0.80 * land.z);
    // bare stones at a mine
    c = mix(c, vec3(0.880, 0.745, 0.640), 0.85 * land.w);
    float pixel = max(fwidth(land.x), 0.02);
    float forest = cover(land.x, pixel);
    c = mix(c, vec3(0.752, 0.850, 0.640), forest);
    float edge = clamp(1.2 * scale - abs(land.x - 0.5) / pixel, 0.0, 1.0);
    c = mix(c, vec3(0.500, 0.640, 0.420), 0.55 * edge * smoothstep(0.07, 0.16, transform.z / scale));

    // the light comes from the upper left
    float light = dot(ground.yz, vec2(0.707));
    c *= mix(vec3(1.0), vec3(0.70, 0.70, 0.80), clamp(-light * 1.5, 0.0, 0.8));
    c += 0.10 * clamp(light * 1.6, 0.0, 1.0) * (1.0 - c);

    vec3 brown = vec3(0.66, 0.42, 0.24);
    c = mix(c, brown, 0.50 * steps.w * contour(height, slope, steps.x, 0.7 * scale));
    c = mix(c, brown, 0.62 * contour(height, slope, steps.y, 0.9 * scale));
    c = mix(c, brown, 0.90 * contour(height, slope, steps.z, 1.5 * scale));

    // what the player can see
    vec2 d = pos - player.xy;
    float dist = length(d) / scale;
    float angle = atan(d.x, -d.y) - player.z;
    angle = abs(angle - 6.2831853 * round(angle / 6.2831853));
    float view = smoothstep(player.w + 0.02, player.w - 0.02, angle) * smoothstep(75.0, 10.0, dist);
    c = mix(c, vec3(0.86, 0.16, 0.10), 0.42 * view);

    // the end of the world, and the frame
    vec2 border = (world.x - abs(p)) * transform.z / scale;
    float inside = min(border.x, border.y);
    c = mix(vec3(0.955, 0.925, 0.850), c, clamp(inside, 0.0, 1.0));
    c = mix(c, vec3(0.25, 0.20, 0.16), clamp(1.5 - abs(inside), 0.0, 1.0));
    float frame = -max(outside.x, outside.y) / scale;
    c = mix(c, vec3(0.955, 0.925, 0.850), step(frame, 6.0));
    c = mix(c, vec3(0.25, 0.20, 0.16), clamp(1.2 - abs(frame - 6.0), 0.0, 1.0));
    frag_color = vec4(c, 1.0);
}
@end
@program sheet vs_sheet fs_sheet

// roads, streams, buildings and letters
@vs vs_line
layout(binding=0) uniform vs_line_params {
    vec4 offset;            // xy: position of the origin, z: scale, w: size of the user interface
    vec4 screen;            // xy: size of the screen, z: smallest width in pixels, w: this much is added to the width
    vec4 style;             // x: length of a dash, y: of a gap, z: 1 for round ends
    vec4 tint;              // w: 0 for the colors of the lines
};
in vec4 ends;
in vec2 line;               // width, length before this part
in vec4 line_color;
out vec4 local;             // xy: position in pixels, x along the line, z: length, w: half of the width
out vec4 color;
out vec3 dash;              // position along the line, dash, gap
void main() {
    vec2 a = ends.xy * offset.z + offset.xy;
    vec2 b = ends.zw * offset.z + offset.xy;
    float len = length(b - a);
    vec2 dir = len > 1e-3 ? (b - a) / len : vec2(1.0, 0.0);
    float width = max(line.x * offset.z, screen.z * offset.w) + 2.0 * screen.w * offset.w;
    // thinner lines than one pixel get transparent
    float r = 0.5 * max(width, 1.0);
    float x = (gl_VertexIndex & 1) == 0 ? -r - 1.0 : len + r + 1.0;
    float y = (gl_VertexIndex >> 1) == 0 ? -r - 1.0 : r + 1.0;
    vec2 pos = a + dir * x + vec2(-dir.y, dir.x) * y;
    local = vec4(x, y, len, style.z > 0.5 ? r : -r);
    color = mix(line_color, vec4(tint.xyz, 1.0), tint.w);
    color.w *= min(width, 1.0);
    dash = vec3(line.y * offset.z + x, style.xy * offset.w);
    gl_Position = vec4(pos.x / screen.x * 2.0 - 1.0, 1.0 - pos.y / screen.y * 2.0, 0.5, 1.0);
}
@end
@fs fs_line
in vec4 local;
in vec4 color;
in vec3 dash;
out vec4 frag_color;
void main() {
    float over = max(-local.x, local.x - local.z);
    float dist;
    if (local.w > 0.0) {
        dist = length(vec2(max(over, 0.0), local.y)) - local.w;
    } else {
        dist = max(abs(local.y) + local.w, over);
    }
    float alpha = clamp(0.5 - dist, 0.0, 1.0);
    if (dash.y > 0.0) {
        float x = mod(dash.x, dash.y + dash.z);
        alpha *= clamp(min(x, dash.y - x) + 0.5, 0.0, 1.0);
    }
    frag_color = vec4(color.xyz, color.w * alpha);
}
@end
@program line vs_line fs_line
