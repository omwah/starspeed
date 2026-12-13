#version 450
// The colour of a point laid on the picture (see blend.vert): blended over it by the pipeline.

layout(location = 0) in vec4 colour;
layout(location = 0) out vec4 colour_out;

void main() {
    colour_out = colour;
}
