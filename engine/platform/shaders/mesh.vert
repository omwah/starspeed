#version 450
// The mesh painter's vertex shader: each point by its draw's matrix (model to clip space, worked
// out on the processor from the game's camera, zoom, window and pixel shape), its place on the
// picture passed on, and its light: the ambient part and the diffuse part facing the light.

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
#ifdef PATTERNED
layout(location = 3) in vec2 on_pattern;

layout(location = 7) out vec2 out_on_pattern;
layout(location = 8) out vec3 out_in_model;
#endif

layout(location = 0) out vec2 out_uv;
layout(location = 1) out float out_shade;
layout(location = 2) out float out_towards; // how far the point faces the light, not clamped

layout(set = 1, binding = 0) uniform draw {
    mat4 clip;  // model to clip space
    vec4 light; // xyz: towards the light in model space, times its strength; w: the ambient part
    vec4 raised; // xyz: the eye in model space; w: how much nearer a face turned to it is tested
};

void main() {
    gl_Position = clip * vec4(position, 1.0);
    if (raised.w > 0.0 && dot(normal, raised.xyz - position) >= 0.0)
        gl_Position.z += raised.w * gl_Position.w;
    out_uv = uv;
#ifdef PATTERNED
    out_on_pattern = on_pattern;
    out_in_model = position;
#endif
    out_towards = dot(normal, light.xyz);
    out_shade = light.w + max(out_towards, 0.0);
}
