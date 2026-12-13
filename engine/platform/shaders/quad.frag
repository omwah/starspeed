#version 450
// The picture of a quad (quad.vert), sampled as its sampler says (nearest or linear).

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 colour_out;

layout(set = 2, binding = 0) uniform sampler2D picture;

void main() {
    colour_out = texture(picture, uv);
}
