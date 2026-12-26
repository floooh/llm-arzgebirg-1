// LLM maintained
// one triangle which covers the viewport
@vs vs_logo
out vec2 uv;
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    uv = vec2(p.x, 1.0 - p.y);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
@end
@fs fs_logo
layout(binding=0) uniform texture2D logo_map;
layout(binding=0) uniform sampler logo_smp;
in vec2 uv;
out vec4 frag_color;
void main() {
    vec4 c = texture(sampler2D(logo_map, logo_smp), uv);
    if (c.w < 0.5) {
        discard;
    }
    frag_color = c;
}
@end
@program logo vs_logo fs_logo
