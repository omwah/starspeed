#version 450
// A picture drawn on a rectangle of the target: two triangles, their corners in clip space (+y up,
// as SDL's GPU gives it) and on the picture.

layout(location = 0) out vec2 out_uv;

layout(set = 1, binding = 0) uniform quad {
    vec4 place; // left, top, right, bottom in clip space
    vec4 from;  // left, top, right, bottom on the picture (0 to 1)
};

const vec2 corners[6] = vec2[](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 0.0),
                               vec2(1.0, 1.0), vec2(0.0, 1.0));

void main() {
    const vec2 c = corners[gl_VertexIndex];
    gl_Position = vec4(mix(place.xy, place.zw, c), 0.0, 1.0);
    out_uv = mix(from.xy, from.zw, c);
}
