#version 450
// The mesh painter's fragment shader: the picture's colour times the base colour, lit (at most
// fully).

layout(location = 0) in vec2 uv;
layout(location = 1) in float shade;

layout(location = 0) out vec4 colour_out;

layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform paint {
    vec4 colour; // the base colour
};

void main() {
    vec4 c = texture(picture, uv) * colour;
    colour_out = vec4(c.rgb * min(shade, 1.0), c.a);
}
