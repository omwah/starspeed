#version 450
// A mesh drawn as the sun sees it, into a shadow map: depth alone, 1 nearest the sun.

layout(location = 0) in vec3 position;

layout(set = 1, binding = 0) uniform draw {
    mat4 to_map; // model to the map's clip space
};

void main() {
    gl_Position = to_map * vec4(position, 1.0);
}
