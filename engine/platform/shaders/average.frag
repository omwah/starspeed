#version 450
// The mean of a layer's samples from their sums (add.frag), as the processor works it out
// (render::mesh_layer), in whole numbers: the colour the mean of the samples that drew on the
// pixel, the alpha the share of them.

layout(set = 2, binding = 0) uniform sampler2D sums; // R16G16B16A16_FLOAT, of the target's size

layout(set = 3, binding = 0) uniform averaging {
    ivec4 samples; // x: how many there are
};

layout(location = 0) out vec4 colour_out;

void main() {
    const ivec4 sum = ivec4(round(texelFetch(sums, ivec2(gl_FragCoord.xy), 0)));
    const int drew = sum.a;
    if (drew == 0) {
        colour_out = vec4(0.0);
        return;
    }
    const ivec3 colour = (sum.rgb + drew / 2) / drew;
    const int alpha = (drew * 255 + samples.x / 2) / samples.x;
    colour_out = vec4(vec3(colour), float(alpha)) / 255.0;
}
