#version 450
// A pixel of a particle: its colour times how much of the pixel it covers, and the coverage, as
// the processor works it out (render::particle_cover), for the pipeline to lay over what is there.

layout(location = 0) flat in vec4 ends;
layout(location = 1) flat in float radius;
layout(location = 2) flat in vec4 colour;
layout(location = 3) flat in uint shape;

layout(location = 0) out vec4 colour_out;

float inside(float r, float away) {
    return clamp(r + 0.5 - away, 0.0, 1.0);
}

void main() {
    const vec2 along = ends.zw - ends.xy;
    const vec2 p = gl_FragCoord.xy - ends.xy;
    const float len = dot(along, along);
    const float at = len > 0.0 ? clamp(dot(p, along) / len, 0.0, 1.0) : 0.0;
    const float away = distance(p, along * at);
    float cover;
    if (shape == 2u) // a puff: three steps from its middle out
        cover = (inside(radius, away) + inside(radius * 0.72, away) + inside(radius * 0.42, away)) / 3.0;
    else
        cover = inside(radius, away);
    if (shape == 1u) // a streak: fainter by thirds towards its tail
        cover *= at < 1.0 / 3.0 ? 1.0 : at < 2.0 / 3.0 ? 0.6 : 0.3;
    const float a = cover * colour.a;
    if (a <= 0.0)
        discard;
    colour_out = vec4(colour.rgb * a, a);
}
