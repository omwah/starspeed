#version 450
#extension GL_GOOGLE_include_directive : require
// The fragment shader of a ball painted from a picture: the side of a cube the pixel's place lies
// towards, the ground the picture has there, and the place on that ground's run of eight tones for how
// far the ball faces the light there (the brightest where the view is not lit), evenly from tone to tone. The picture
// is as present::ball_levels makes it: four grounds to a texel, then the colours; or, `in_colour`, a colour to a
// texel, of which that place says how much shows (present::ball_light).

layout(location = 0) in vec3 at;

layout(location = 0) out vec4 colour_out;

layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform ball {
    vec4 light; // xyz: towards the light in model space (length 1); w above 0: not lit
    int side;   // pixels of each side of the cube
    int in_colour;
    float night; // the part of its colours that the night side of one in colour shows
};
#include "run_place.glsl"
#ifdef PATTERNED
#define PATTERN_BINDING 1
#include "pattern.glsl"
#endif

void main() {
#ifdef PATTERNED
    vec4 found = pattern_here();
#endif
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
    // (The light moves evenly from tone to tone: a world has no bands.)
    float reached = 7.0;
    float facing = 1.0;
    if (light.w == 0.0) {
        facing = dot(n, light.xyz);
        reached = run_place(8, facing);
    }
#ifdef PATTERNED
    if (reached > 0.0)
        reached = clamp(reached + pattern_detail(found, facing), min(1.0, reached), 7.0);
#endif
    if (in_colour != 0) {
        vec3 full = texelFetch(picture, ivec2(place.x, face * side + place.y), 0).rgb;
        colour_out = vec4(full * (night + (1.0 - night) * reached / 7.0), 1.0);
        return;
    }
    int ground = int(texelFetch(picture, ivec2(place.x >> 2, face * side + place.y), 0)[place.x & 3] * 255.0 + 0.5);
    int tone = int(reached);
    int entry = (ground + tone) % 256, next = (ground + min(tone + 1, 7)) % 256;
    int wide = side / 4;
    vec3 low = texelFetch(picture, ivec2(entry % wide, 6 * side + entry / wide), 0).rgb;
    vec3 high = texelFetch(picture, ivec2(next % wide, 6 * side + next / wide), 0).rgb;
    colour_out = vec4(mix(low, high, reached - float(tone)), 1.0);
}
