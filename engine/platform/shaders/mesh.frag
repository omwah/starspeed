#version 450
#ifdef PATTERNED
#extension GL_GOOGLE_include_directive : require
#endif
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
#ifdef PATTERNED
#define PATTERN_BINDING 1
#include "pattern.glsl"
#include "pattern_mark.glsl"
#endif

void main() {
#ifdef PATTERNED
    vec4 found = pattern_here();
    vec4 over = laid_over(found, marking_here(uv));
    float detail = pattern_detail(found, towards);
#endif
    if (steps > 0) {
        int at = 0;
        if (steps > 1 && towards > 0.0)
            at = 1 + min(steps - 2, int(floor(towards * float(steps - 1))));
#ifdef PATTERNED
        colour_out = vec4(over_run(run_moved(float(at), detail), over), 1.0);
#else
        colour_out = vec4(run[at].rgb, 1.0);
#endif
        return;
    }
#ifdef PATTERNED
    vec4 c = marked == 1 ? colour : texture(picture, uv) * colour;
    c.rgb = (c.rgb * (1.0 - over.a) + over.rgb) * (1.0 + detail);
#else
    vec4 c = texture(picture, uv) * colour;
#endif
    colour_out = vec4(c.rgb * min(shade, 1.0), c.a);
}
