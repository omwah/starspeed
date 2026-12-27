#version 450
// A particle (render::gpu_particle), an instance: the box of pixels its shape reaches, turned along
// it, at its own depth, so that what the pass drew nearer than it hides it.

layout(location = 0) in vec4 ends;    // from (its head) and to (its tail; the same for one round)
layout(location = 1) in float radius; // in pixels
layout(location = 2) in float depth;  // as the depth kept: 1 near to 0 far
layout(location = 3) in vec4 colour;
layout(location = 4) in uint shape;   // render::particle_shape

layout(set = 1, binding = 0) uniform target {
    ivec4 size; // the layer's width and height in pixels (x, y)
};

layout(location = 0) flat out vec4 out_ends;
layout(location = 1) flat out float out_radius;
layout(location = 2) flat out vec4 out_colour;
layout(location = 3) flat out uint out_shape;

void main() {
    out_ends = ends;
    out_radius = radius;
    out_colour = colour;
    out_shape = shape;
    const vec2 along = ends.zw - ends.xy;
    const float far = length(along);
    const vec2 way = far > 0.0 ? along / far : vec2(1.0, 0.0);
    const vec2 across = vec2(-way.y, way.x);
    const float reach = radius + 1.0;
    // (Two triangles: corners 0, 1, 2 and 2, 1, 3 of the box.)
    const int corners[6] = int[6](0, 1, 2, 2, 1, 3);
    const int corner = corners[gl_VertexIndex % 6];
    const vec2 at = ((corner & 1) != 0 ? ends.zw + way * reach : ends.xy - way * reach) +
                    across * ((corner & 2) != 0 ? reach : -reach);
    // (Clip space as SDL's GPU gives it: +y up.)
    gl_Position = vec4(at.x / float(size.x) * 2.0 - 1.0, 1.0 - at.y / float(size.y) * 2.0, depth, 1.0);
}
