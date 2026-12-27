#version 450
// The particles of a layer laid over its meshes, as the processor lays them
// (render::lay_particles): the particles' picture holds their colour times their coverage; the
// layer, and what is written here, a colour and the share of the pixel it covers.

layout(set = 2, binding = 0) uniform sampler2D meshes;    // the layer, of the target's size
layout(set = 2, binding = 1) uniform sampler2D particles; // of the same size

layout(set = 3, binding = 0) uniform laying {
    ivec4 mode; // x: 1 where the layer's alpha is the share of its samples, 0 where any is all
};

layout(location = 0) out vec4 colour_out;

void main() {
    const ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 under = texelFetch(meshes, p, 0);
    if (mode.x == 0 && under.a > 0.0)
        under.a = 1.0;
    const vec4 over = texelFetch(particles, p, 0);
    if (over.a <= 0.0) {
        colour_out = under;
        return;
    }
    const float left = under.a * (1.0 - over.a);
    const float all = over.a + left;
    colour_out = vec4((over.rgb + under.rgb * left) / all, all);
}
