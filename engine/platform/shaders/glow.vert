#version 450
// One disc of a lamp's glow (render::gpu_glow), drawn on the layer the GPU drew the meshes of its
// pass on: the square of pixels about the lamp's middle that the disc reaches, the pixels outside
// the disc left out by glow.frag. It is drawn only where the lamp is in sight: where what the pass
// drew at the middle's pixel is not nearer than the lamp itself there (its depth, within `slack`).
// Elsewhere the square is put outside the target, and nothing is drawn.

layout(location = 0) in ivec4 ring;  // x, y: the middle's pixel; z: the radius; w: the weight (256ths)
layout(location = 1) in vec4 colour; // the lamp's colour
layout(location = 2) in float depth; // the lamp's depth at the middle's pixel

layout(set = 0, binding = 0) uniform sampler2D depths; // the depth the pass's meshes left

layout(set = 1, binding = 0) uniform target {
    ivec4 size; // the layer's width and height in pixels (x, y)
    vec4 slack; // x: how much nearer than the lamp a depth may be and still be the lamp's
};

layout(location = 0) flat out ivec4 out_ring;
layout(location = 1) flat out vec4 out_colour;

void main() {
    out_ring = ring;
    out_colour = colour;
    const float held = texelFetch(depths, ring.xy, 0).r;
    if (depth > held + slack.x) {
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
    gl_Position = vec4(at.x / float(size.x) * 2.0 - 1.0, 1.0 - at.y / float(size.y) * 2.0, 0.0, 1.0);
}
