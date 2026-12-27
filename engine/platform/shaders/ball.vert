#version 450
// The vertex shader of a ball painted from a picture (render::gpu_draw::ball): each point by its
// draw's matrix, its place in the model passed on.

layout(location = 0) in vec3 position;

layout(location = 0) out vec3 out_at;
#ifdef PATTERNED
layout(location = 7) out vec2 out_on_pattern;
layout(location = 8) out vec3 out_in_model;
#endif

layout(set = 1, binding = 0) uniform draw {
    mat4 clip; // model to clip space
    vec4 light;
    vec4 raised;
};

void main() {
    gl_Position = clip * vec4(position, 1.0);
    out_at = position;
#ifdef PATTERNED
    out_on_pattern = vec2(0.0);
    out_in_model = position;
#endif
}
