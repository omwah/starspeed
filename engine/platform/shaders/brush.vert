#version 450
// A stroke of a brush (render::brush_stroke): the units from the one whose middle is at the first
// end to the one whose middle is at the second, one unit thick, drawn at the target's pixels
// (`size.z` to a unit) where the ends may fall between them. The square of pixels about it, a
// pixel more each way, is drawn; brush.frag works out how much of each pixel the stroke covers.
// Its colour is the palette entry's in the frame's palette.

layout(location = 0) in vec4 ends;   // x0, y0, x1, y1: the end units' middles, in units
layout(location = 1) in uint colour; // the palette entry (the low eight bits)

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
    out_colour = vec3(texelFetch(palettes, ivec2(int(colour & 255u), 0), 0).rgb) / 255.0;
    // (Two triangles: corners 0, 1, 2 and 2, 1, 3 of the square.)
    const int corners[6] = int[6](0, 1, 2, 2, 1, 3);
    const int corner = corners[gl_VertexIndex % 6];
    const vec2 from = floor(min(a, b) - vec2(h + 1.0));
    const vec2 to = ceil(max(a, b) + vec2(h + 1.0));
    const vec2 at = vec2((corner & 1) != 0 ? to.x : from.x, (corner & 2) != 0 ? to.y : from.y);
    // (Clip space as SDL's GPU gives it: +y up.)
    gl_Position = vec4(at.x / size.x * 2.0 - 1.0, 1.0 - at.y / size.y * 2.0, 0.0, 1.0);
}
