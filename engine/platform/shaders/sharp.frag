#version 450
// The picture of a quad (quad.vert) scaled sharp-bilinear: as if it were first scaled up by a whole
// number (`size.zw`, across and down) taking the nearest pixel, and that then scaled the rest of the
// way with a linear filter. A target pixel well inside one of the picture's pixels takes its colour
// as it is; one on the seam between two is blended over the width of one of the scaled-up pixels.
// With a whole number of 1 it is the linear filter. The sampler is linear.

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 colour_out;

layout(set = 2, binding = 0) uniform sampler2D picture;

layout(set = 3, binding = 0) uniform sharp {
    vec4 size; // the picture's width and height in pixels; the whole numbers across and down
};

void main() {
    const vec2 texel = uv * size.xy;
    const vec2 floored = floor(texel);
    const vec2 centre = fract(texel) - 0.5;
    const vec2 region = 0.5 - 0.5 / size.zw;
    const vec2 f = (centre - clamp(centre, -region, region)) * size.zw + 0.5;
    colour_out = texture(picture, (floored + f) / size.xy);
}
