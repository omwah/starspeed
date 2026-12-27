// What the fragment shaders of a mesh with a pattern or a marking share (included where PATTERNED
// is defined): what is laid on it here, as render::patterned_colour has it for the software
// painter. PATTERN_BINDING is the first binding free for its two pictures.

layout(location = 7) in vec2 on_pattern; // the place on a pattern laid on the faces
layout(location = 8) in vec3 in_model;   // and in the model, for one laid by direction

layout(set = 2, binding = PATTERN_BINDING) uniform sampler2D pattern_flat;
layout(set = 2, binding = PATTERN_BINDING + 1) uniform samplerCube pattern_round;
layout(set = 3, binding = 1) uniform laid {
    vec4 seen_from;   // xyz: the eye in model space
    int pattern_kind; // 0: none, 1: greys that make the colour lighter or darker, 2: a picture
    int pattern_lay;  // 0: on the faces, 1: by direction, 2: that on a sun, 3: by direction, unfaded
    int marked;       // 1: `picture` is a marking (its colour times its alpha), looked up at uv
    float strength;
    float mark_share;
    float lowest;     // the lowest place on a colour run a lit face is darkened to
};

// How far the pattern takes the colour here, -strength to strength, on a face turned `towards` the
// light (of which a world's fades towards the night, and a sun's towards the sun's edge).
float pattern_detail(vec4 found, float towards) {
    if (pattern_kind != 1)
        return 0.0;
    float share = 1.0;
    if (pattern_lay == 1)
        share = clamp(towards * 4.0, 0.0, 1.0);
    else if (pattern_lay == 2)
        share = clamp(dot(normalize(in_model), normalize(seen_from.xyz - in_model)) * 2.0 - 0.2,
                      0.0, 1.0);
    return (found.r * 255.0 - 128.0) / 127.0 * strength * share;
}

// The pattern here. (To be called where every pixel of the draw calls it.)
vec4 pattern_here() {
    return pattern_lay == 0 ? texture(pattern_flat, on_pattern) : texture(pattern_round, in_model);
}

float brightest(vec3 c) {
    return max(c.r, max(c.g, c.b));
}
