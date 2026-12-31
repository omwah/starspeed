#version 450
// A stroke of a brush (render::brush_stroke): the units from the one whose middle is at the first
// end to the one whose middle is at the second, one unit thick, drawn at the target's pixels
// (`size.z` to a unit) where the ends may fall between them. The rectangle about it, along and
// across it and a pixel more each way, is drawn; brush.frag works out how much of each pixel the
// stroke covers.
// Its colour is the palette entry's in the frame's palette, or its own (render::ink).

layout(location = 0) in vec4 ends;   // x0, y0, x1, y1: the end units' middles, in units
layout(location = 1) in uint colour; // the palette entry, or 1 << 24 and red, green and blue below it

layout(set = 0, binding = 0) uniform usampler2D palettes; // 256 x 2: the frame's in row 0

layout(set = 1, binding = 0) uniform target {
    vec4 size; // x, y: the target's width and height in pixels; z: pixels to a unit
};

layout(location = 0) flat out vec4 out_ends; // the ends in pixels
layout(location = 1) flat out float out_half; // half the stroke's width in pixels
layout(location = 2) flat out vec3 out_colour;

void main() {
    const float k = size.z;
    const vec2 a = ends.xy * k, b = ends.zw * k;
    const float h = 0.5 * k;
    out_ends = vec4(a, b);
    out_half = h;
    const uvec3 shade = (colour >> 24u) != 0u
                            ? uvec3(colour >> 16u, colour >> 8u, colour) & 255u
                            : texelFetch(palettes, ivec2(int(colour & 255u), 0), 0).rgb;
    out_colour = vec3(shade) / 255.0;
    // The rectangle about the stroke, along it and across it, a pixel more each way than the
    // stroke reaches (half its width past each end and to each side): a slanting streak covers no
    // more pixels than it is long and wide. (A dot is the square about it.) Two triangles: corners
    // 0, 1, 2 and 2, 1, 3.
    const vec2 d = b - a;
    const float length_of = length(d);
    const vec2 along = length_of > 1.0e-4 ? d / length_of : vec2(1.0, 0.0);
    const vec2 across = vec2(-along.y, along.x);
    const vec2 middle = 0.5 * (a + b);
    const float reach_along = 0.5 * length_of + h + 1.0, reach_across = h + 1.0;
    const int corners[6] = int[6](0, 1, 2, 2, 1, 3);
    const int corner = corners[gl_VertexIndex % 6];
    const vec2 at = middle + along * ((corner & 1) != 0 ? reach_along : -reach_along) +
                    across * ((corner & 2) != 0 ? reach_across : -reach_across);
    // (Clip space as SDL's GPU gives it: +y up.)
    gl_Position = vec4(at.x / size.x * 2.0 - 1.0, 1.0 - at.y / size.y * 2.0, 0.0, 1.0);
}
