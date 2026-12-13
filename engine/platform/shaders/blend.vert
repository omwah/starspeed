#version 450
// A colour laid partly over a pixel of the picture (render::pending_blend): a point on that pixel's
// centre, one pixel large, in the colour; the GPU's blending lays it over what the pixel shows.
// Points are drawn in the order given, so colours laid on one pixel are laid in the order drawn.

layout(location = 0) in uint at;     // the pixel, row-major
layout(location = 1) in vec4 colour; // its colour and coverage

layout(location = 0) out vec4 out_colour;

layout(set = 1, binding = 0) uniform picture {
    ivec4 size; // the picture's width and height in pixels (x, y)
};

void main() {
    const uint across = uint(size.x);
    const vec2 centre = vec2(float(at % across) + 0.5, float(at / across) + 0.5);
    // (Clip space as SDL's GPU gives it: +y up.)
    gl_Position = vec4(centre.x / float(size.x) * 2.0 - 1.0, 1.0 - centre.y / float(size.y) * 2.0,
                       0.0, 1.0);
    gl_PointSize = 1.0;
    out_colour = colour;
}
