// LLM maintained
// Slowly replaces the shadows of the mountains with the new ones, see sunmap.c.
@vs vs_sunmap
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
@end

@fs fs_sunmap
layout(binding=0) uniform sunmap_params {
    vec4 amount;        // x: how much of the new map
};
layout(binding=0) uniform texture2D new_map;
layout(binding=0) uniform sampler new_smp;
out vec4 frag_color;
void main() {
    frag_color = vec4(texelFetch(sampler2D(new_map, new_smp), ivec2(gl_FragCoord.xy), 0).xyz, amount.x);
}
@end
@program sunmap vs_sunmap fs_sunmap
