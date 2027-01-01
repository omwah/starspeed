#version 450
// A mesh drawn as the sun sees it, into a shadow map: depth alone, 1 nearest the sun. With CUTOUT
// defined, the place on its picture too, which cuts holes in it.

layout(location = 0) in vec3 position;
#ifdef CUTOUT
layout(location = 2) in vec2 uv;

layout(location = 0) out vec2 out_uv;
#endif

layout(set = 1, binding = 0) uniform draw {
    mat4 to_map; // model to the map's clip space
};

void main() {
    gl_Position = to_map * vec4(position, 1.0);
#ifdef CUTOUT
    out_uv = uv;
#endif
}
