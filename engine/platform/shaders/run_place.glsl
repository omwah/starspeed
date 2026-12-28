// The place on a colour run of `steps` (its entries at whole numbers) of a surface lit evenly and
// turned `t` towards the light, as render::run_place has it.
float run_place(int steps, float t) {
    float last = float(max(steps - 1, 0));
    return clamp(t * last + 0.5, 0.0, last);
}
