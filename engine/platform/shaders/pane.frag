#version 450
// A pixel of a pane of glass: its colour times how much of what is behind it that covers, and the
// coverage, for the pipeline to lay over what is there.

layout(location = 0) flat in vec4 colour;

layout(location = 0) out vec4 colour_out;

void main() {
    colour_out = vec4(colour.rgb * colour.a, colour.a);
}
