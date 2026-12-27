#version 450
// The mesh painter's vertex shader for a face lit by a sun: as mesh.vert, with the point's places
// in the shadow maps, looked up a little out along its normal so that a face does not shade
// itself.

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
#ifdef PATTERNED
layout(location = 3) in vec2 on_pattern;

layout(location = 7) out vec2 out_on_pattern;
layout(location = 8) out vec3 out_in_model;
#endif

layout(location = 0) out vec2 out_uv;
layout(location = 1) out float out_towards;
layout(location = 2) out vec3 out_map0;
layout(location = 3) out vec3 out_map1;
layout(location = 4) out vec3 out_map2;
layout(location = 5) out vec3 out_at;     // the point in model space
layout(location = 6) out vec3 out_normal; // and its normal

layout(set = 1, binding = 0) uniform draw {
    mat4 clip;    // model to clip space
    vec4 light;   // xyz: towards the sun in model space, of length 1
    vec4 raised;  // xyz: the eye in model space; w: how much nearer a face turned to it is tested
    mat4 in_map[3]; // model to each map's clip space, the sharpest first
    vec4 offset;    // x, y, z: how far out along the normal a point is looked up in each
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
    out_at = position;
    out_normal = normal;
    out_towards = dot(normal, light.xyz);
    float length_of = length(normal);
    vec3 out_of = length_of > 0.0 ? normal / length_of : vec3(0.0);
    out_map0 = (in_map[0] * vec4(position + out_of * offset.x, 1.0)).xyz;
    out_map1 = (in_map[1] * vec4(position + out_of * offset.y, 1.0)).xyz;
    out_map2 = (in_map[2] * vec4(position + out_of * offset.z, 1.0)).xyz;
}
