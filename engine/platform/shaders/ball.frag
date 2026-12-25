#version 450
// The fragment shader of a ball painted from a picture: the side of a cube the pixel's place lies
// towards, the ground the picture has there, and the tone of that ground's run for how far the
// ball faces the light there (the brightest where the view is not lit), as it stands. The picture
// is as present::ball_levels makes it: four grounds to a texel, then the colours.

layout(location = 0) in vec3 at;

layout(location = 0) out vec4 colour_out;

layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform ball {
    vec4 light; // xyz: towards the light in model space (length 1); w above 0: not lit
    int side;   // pixels of each side of the cube
};

void main() {
    vec3 n = normalize(at);
    // (The model's own axes, as its file has them: half a turn about the up axis.)
    vec3 d = vec3(-n.x, n.y, -n.z);
    vec3 size = abs(d);
    int face;
    vec2 on;
    float along;
    if (size.x >= size.y && size.x >= size.z) {
        face = d.x > 0.0 ? 0 : 1;
        along = size.x;
        on = vec2(d.x > 0.0 ? -d.z : d.z, -d.y);
    } else if (size.y >= size.z) {
        face = d.y > 0.0 ? 2 : 3;
        along = size.y;
        on = vec2(d.x, d.y > 0.0 ? d.z : -d.z);
    } else {
        face = d.z > 0.0 ? 4 : 5;
        along = size.z;
        on = vec2(d.z > 0.0 ? d.x : -d.x, -d.y);
    }
    ivec2 place = clamp(ivec2((on + along) * (0.5 * float(side) / along)), ivec2(0), ivec2(side - 1));
    int ground = int(texelFetch(picture, ivec2(place.x >> 2, face * side + place.y), 0)[place.x & 3] * 255.0 + 0.5);
    int tone = 7;
    if (light.w == 0.0) {
        float towards = dot(n, light.xyz);
        tone = towards > 0.0 ? 1 + min(6, int(floor(towards * 7.0))) : 0;
    }
    int entry = (ground + tone) % 256;
    int wide = side / 4;
    colour_out = vec4(texelFetch(picture, ivec2(entry % wide, 6 * side + entry / wide), 0).rgb, 1.0);
}
