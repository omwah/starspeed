#version 450
// One disc of a lamp's glow (render::gpu_glow), drawn on the layer the GPU drew the meshes of its
// pass on: the square of pixels about the lamp's middle that the disc reaches, the pixels outside
// the disc left out by glow.frag. It is drawn only where the lamp is in sight, as the painters
// take it: where the pixel the pass left at one of its four sights (the middle, or points on the
// lamp's own faces) shows the lamp's own colour, within 4 a channel (nothing else is drawn over
// the lamp there). Elsewhere the square is put outside the target, and nothing is drawn.

layout(location = 0) in ivec4 ring;  // x, y: the middle's pixel; z: the radius; w: the weight (256ths)
layout(location = 1) in vec4 colour; // the lamp's colour
layout(location = 2) in ivec4 sights_a; // the pixels of the first two sights
layout(location = 3) in ivec4 sights_b; // the pixels of the other two
layout(location = 4) in float depth;    // what the pass drew nearer than this hides the disc

layout(set = 0, binding = 0) uniform sampler2D colours; // the colours the pass's meshes left

layout(set = 1, binding = 0) uniform target {
    ivec4 size; // the layer's width and height in pixels (x, y)
};

layout(location = 0) flat out ivec4 out_ring;
layout(location = 1) flat out vec4 out_colour;

void main() {
    out_ring = ring;
    out_colour = colour;
    const ivec3 own = ivec3(round(colour.rgb * 255.0));
    const ivec2 sights[4] = ivec2[4](sights_a.xy, sights_a.zw, sights_b.xy, sights_b.zw);
    bool seen = false;
    for (int i = 0; i < 4; ++i) {
        const ivec3 shown = ivec3(round(texelFetch(colours, sights[i], 0).rgb * 255.0));
        seen = seen || !any(greaterThan(abs(shown - own), ivec3(4)));
    }
    if (!seen) {
        gl_Position = vec4(2.0, 2.0, 0.0, 1.0);
        return;
    }
    // (Two triangles: corners 0, 1, 2 and 2, 1, 3 of the square.)
    const int corners[6] = int[6](0, 1, 2, 2, 1, 3);
    const int corner = corners[gl_VertexIndex % 6];
    const vec2 from = vec2(ring.xy - ring.zz);
    const vec2 to = vec2(ring.xy + ring.zz + 1);
    const vec2 at = vec2((corner & 1) != 0 ? to.x : from.x, (corner & 2) != 0 ? to.y : from.y);
    // (Clip space as SDL's GPU gives it: +y up.)
    gl_Position = vec4(at.x / float(size.x) * 2.0 - 1.0, 1.0 - at.y / float(size.y) * 2.0, depth, 1.0);
}
