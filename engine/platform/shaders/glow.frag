#version 450
// A pixel of a glow's disc (see glow.vert): inside the disc (its distance from the middle's pixel,
// in whole pixels, not past the radius), the lamp's colour with the disc's weight as its alpha,
// for the pipeline to lay over the layer's colour; or, drawn a second time for the layer's alpha,
// opaque.

layout(location = 0) flat in ivec4 ring;
layout(location = 1) flat in vec4 colour;

layout(location = 0) out vec4 colour_out;

layout(set = 3, binding = 0) uniform glowing {
    ivec4 mode; // x: 0 the colour, 1 the alpha
};

void main() {
    const ivec2 d = ivec2(gl_FragCoord.xy) - ring.xy;
    if (d.x * d.x + d.y * d.y > ring.z * ring.z)
        discard;
    colour_out = mode.x == 1 ? vec4(0.0, 0.0, 0.0, 1.0) : vec4(colour.rgb, float(ring.w) / 256.0);
}
