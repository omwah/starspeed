#version 450
// A pane of glass (render::gpu_pane), an instance: a triangle in the layer's pixels, each corner at
// its own depth, so that what the pass drew nearer than it hides it.

layout(location = 0) in vec3 first; // a corner: across, down, and its depth (1 near to 0 far)
layout(location = 1) in vec3 second;
layout(location = 2) in vec3 third;
layout(location = 3) in vec4 colour;

layout(set = 1, binding = 0) uniform target {
    ivec4 size; // the layer's width and height in pixels (x, y)
};

layout(location = 0) flat out vec4 out_colour;

void main() {
    out_colour = colour;
    const int corner = gl_VertexIndex % 3;
    const vec3 at = corner == 0 ? first : corner == 1 ? second : third;
    // (Clip space as SDL's GPU gives it: +y up.)
    gl_Position = vec4(at.x / float(size.x) * 2.0 - 1.0, 1.0 - at.y / float(size.y) * 2.0, at.z, 1.0);
}
