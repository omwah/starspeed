#version 450
// A pixel of a stroke (see brush.vert): how much of the pixel the stroke covers, taken along it and
// across it (a box filter: where the stroke lies square on the pixels, the share of the pixel's
// area it covers), as the alpha of its colour, for the pipeline to lay over what the strokes before
// it left (the target keeps the colour times the coverage, and the coverage). A stroke whose ends
// lie on the units' middles covers each pixel of its units wholly and no other.

layout(location = 0) flat in vec4 ends;
layout(location = 1) flat in float half_width;
layout(location = 2) flat in vec3 colour;

layout(location = 0) out vec4 colour_out;

layout(set = 3, binding = 0) uniform drawing {
    ivec4 mode; // x: 1 to draw every pixel the stroke's rectangle reaches, opaque (for tests)
};

void main() {
    const vec2 a = ends.xy, b = ends.zw;
    const vec2 d = b - a;
    const float length_of = length(d);
    const vec2 along = length_of > 1.0e-4 ? d / length_of : vec2(1.0, 0.0);
    const vec2 across = vec2(-along.y, along.x);
    const vec2 r = gl_FragCoord.xy - 0.5 * (a + b);
    const float on = clamp(0.5 * length_of + half_width + 0.5 - abs(dot(r, along)), 0.0, 1.0);
    const float over = clamp(half_width + 0.5 - abs(dot(r, across)), 0.0, 1.0);
    const float covered = on * over;
    if (mode.x == 1) {
        colour_out = vec4(colour, 1.0);
        return;
    }
    if (covered <= 0.0)
        discard;
    colour_out = vec4(colour, covered);
}
