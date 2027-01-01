// LLM maintained
// A stick for fingers: a ring with a knob, and a symbol for what it does. Only distances to simple shapes, no texture.
@ctype vec4 vec4_t

@vs vs
layout(binding=0) uniform vs_params {
    vec4 rect;              // left, top, right, bottom in pixels
    vec4 screen;            // xy: size in pixels, z: size of the user interface
};
out vec2 pos;               // from the center of the ring, without the size of the user interface
void main() {
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    vec2 p = mix(rect.xy, rect.zw, corner);
    pos = (corner - 0.5) * (rect.zw - rect.xy) / screen.z;
    gl_Position = vec4(p.x / screen.x * 2.0 - 1.0, 1.0 - p.y / screen.y * 2.0, 0.5, 1.0);
}
@end

@fs fs
layout(binding=1) uniform fs_params {
    vec4 stick;             // xy: position of the knob, z: radius of the ring, w: size of the user interface
    vec4 look;              // x: opacity, y: 1 for an eye, 0 for four arrows
};
in vec2 pos;
out vec4 frag_color;

// the corner of the arrow is at the origin, it points upwards
float arrow(vec2 p) {
    vec2 q = vec2(abs(p.x), p.y);
    float t = clamp(dot(q, vec2(0.7071)), 0.0, 8.0);
    return length(q - t * vec2(0.7071)) - 1.0;
}

float eye(vec2 p) {
    // the lids are two arcs which meet in the corners
    float lids = abs(length(vec2(p.x, abs(p.y) + 8.0)) - 14.0) - 0.8;
    return min(abs(p.x) < 11.6 ? lids : 1e3, length(p) - 2.6);
}

// how much of a pixel is covered
float cover(float dist) {
    return clamp(0.5 - dist * stick.w, 0.0, 1.0);
}

void main() {
    float ring = length(pos) - stick.z;
    vec2 k = pos - stick.xy;
    float knob = length(k) - 21.0;
    float lines = min(abs(ring) - 0.8, abs(knob) - 0.8);
    if (look.y > 0.5) {
        lines = min(lines, eye(k));
    } else {
        // the same arrow in four directions
        vec2 p = abs(pos.x) > abs(pos.y) ? vec2(pos.y, -abs(pos.x)) : vec2(pos.x, -abs(pos.y));
        lines = min(lines, arrow(p + vec2(0.0, stick.z - 9.0)));
    }
    // a dark edge makes the lines visible in front of a bright sky
    float light = cover(lines);
    float dark = 0.45 * exp(-max(lines, 0.0) * 0.7);
    float fill = max(0.10 * cover(ring), 0.28 * cover(knob));
    float a = max(light, fill);
    float alpha = a + dark * (1.0 - a);
    frag_color = vec4(vec3(1.0, 0.97, 0.88) * (a / max(alpha, 1e-3)), alpha * look.x);
}
@end

@program sticks vs fs
