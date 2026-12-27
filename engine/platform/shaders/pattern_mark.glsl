// The marking of a mesh here, and what lies over its surface: for the shaders that have a `picture`
// and a colour run (included after pattern.glsl and the block `paint`).

// The marking (nothing outside its square, whose edge is a pixel soft).
vec4 marking_here(vec2 at) {
    vec4 found = texture(picture, at);
    if (marked == 0)
        return vec4(0.0);
    vec2 inside = clamp((0.5 - abs(at - 0.5)) / max(fwidth(at), vec2(1e-6)) + 0.5, 0.0, 1.0);
    return found * (inside.x * inside.y * mark_share);
}

// What lies over the surface's own colour: a pattern that is a picture, and the marking on it.
vec4 laid_over(vec4 pattern, vec4 mark) {
    vec4 under = pattern_kind == 2 ? pattern : vec4(0.0);
    return mark + under * (1.0 - mark.a);
}

// The colour `along` the run (its entries at whole numbers), moved by the pattern. The night
// colour, at 0, is left as it is.
vec3 run_moved(float along, float detail) {
    float last = float(max(steps - 1, 0));
    if (along > 0.0)
        along = clamp(along + detail, min(lowest, along), last);
    int low = int(along);
    return mix(run[low].rgb, run[min(low + 1, steps - 1)].rgb, along - float(low));
}

// `over` laid on the colour `c` of a run, as bright as that is among the run's colours.
vec3 over_run(vec3 c, vec4 over) {
    float full = brightest(run[steps - 1].rgb);
    float light = full > 0.0 ? min(brightest(c) / full, 1.0) : 0.0;
    return c * (1.0 - over.a) + over.rgb * light;
}
