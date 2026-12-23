#version 450
// One sample of a layer of several (render::mesh_layer::samples) added to the sums of them: what
// the sample drew at the pixel (its colour in whole numbers, 0 to 255, and one for having drawn;
// nothing where its alpha is 0), for the pipeline to add to a target of half floats, which hold
// every whole number the sums of eight samples come to.

layout(set = 2, binding = 0) uniform sampler2D drawn; // the sample, R8G8B8A8_UNORM, of the target's size

layout(location = 0) out vec4 sum_out;

void main() {
    const vec4 c = texelFetch(drawn, ivec2(gl_FragCoord.xy), 0);
    if (c.a == 0.0)
        discard;
    sum_out = vec4(round(c.rgb * 255.0), 1.0);
}
