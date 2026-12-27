#version 450
// The mesh painter's fragment shader: the picture's colour times the base colour, lit (at most
// fully); or, for a draw with a colour run, the run's entry for how far the face is turned to the
// light, as it stands. The order (the light amount, then the colour or the run's step) is that of
// engine/render/surface.h, which the software painter follows.

layout(location = 0) in vec2 uv;
layout(location = 1) in float shade;
layout(location = 2) in float towards;

layout(location = 0) out vec4 colour_out;

layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform paint {
    vec4 colour; // the base colour
    vec4 run[8]; // the colour run
    int steps;   // how many of them (0: none)
};

void main() {
    if (steps > 0) {
        int at = 0;
        if (steps > 1 && towards > 0.0)
            at = 1 + min(steps - 2, int(floor(towards * float(steps - 1))));
        colour_out = vec4(run[at].rgb, 1.0);
        return;
    }
    vec4 c = texture(picture, uv) * colour;
    colour_out = vec4(c.rgb * min(shade, 1.0), c.a);
}
