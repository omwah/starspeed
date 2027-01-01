#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_control_flow_attributes : require
// The mesh painter's fragment shader for a face lit by a sun: as mesh.frag, with the light amount
// taking the sun only where no shadow map holds something nearer it. A face of a colour run takes
// its first entry, its night colour, in shadow. The first (sharpest) map the point lies in is
// read. Where the pass asks for it a weak light from the eye keeps the form of what is in shade.
// Lamps add their light to the sun's, on the side of a face turned to them and up to their
// reach, with a faint tint of their colour; the strongest cones throw shadows of their own. Last, a
// face that shines catches the sun and the lamps in hard glints of two steps: towards the light's
// colour, or, on a colour run, towards the run's last entry, so that no colour comes in that the
// model has not.
// With CUTOUT defined, for a mesh whose picture cuts holes in it, what the picture covers too little
// of is left out.
// With SHARP defined it is what a pass whose shadows have sharp edges, and none from lamps, takes:
// the same picture from a much smaller shader. (The loops are asked to stay loops: written out they
// are more than some graphics chips can run sixteen pixels of at a time.)

layout(location = 0) in vec2 uv;
layout(location = 1) in float towards;
layout(location = 2) in vec3 in_map0;
layout(location = 3) in vec3 in_map1;
layout(location = 4) in vec3 in_map2;
layout(location = 5) in vec3 at_point;
layout(location = 6) in vec3 at_normal;

layout(location = 0) out vec4 colour_out;

layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 2, binding = 1) uniform sampler2D map0;
layout(set = 2, binding = 2) uniform sampler2D map1;
layout(set = 2, binding = 3) uniform sampler2D map2;
layout(set = 2, binding = 4) uniform sampler2D lamp_map0;
layout(set = 2, binding = 5) uniform sampler2D lamp_map1;
layout(set = 3, binding = 0) uniform paint {
    vec4 colour; // the base colour
    vec4 run[8]; // the colour run
    int steps;   // how many of them (0: none)
    float ambient;
    float diffuse;
    float turned; // how far along a run facing the sun takes a face
    float share;  // how much of the sun reaches the body at all
    float soft;  // texels the edges are spread over (0: sharp)
    int evenly;  // 1: the light moves evenly along the run
    vec4 bias;   // x, y, z: of each map
    float fill;  // how far along a run a face in shade still is
    int lamps;   // how many lamps light the body
#ifdef CUTOUT
    float cutoff; // what covers less than this is not there
#endif
    vec4 lamp_at[8];     // xyz: in model space; w: the reach
    vec4 lamp_colour[8]; // rgb; w: the strength
    vec4 lamp_facing[8]; // xyz: the way a cone points; w: the cosine of its half angle, -2: none
    vec4 eye;     // xyz: the eye in model space; w: how much the face shines (0: dull)
    vec4 light_way; // xyz: the way to the sun in model space; w: what a weak light from the eye
                    // adds in shade (0: there is none)
    vec4 glints;  // x: how strong the sun's glints are, y: the lamps'
    vec4 thrown;  // x, y: which lamp of the body throws the shadows of each lamp map (-1: none);
                  // z, w: how dark they are (1: whole)
    vec4 lamp_texel;        // x, y: a texel of each lamp map, for each unit away from the lamp
    mat4 to_lamp_map[2];    // model to each lamp map's clip space (depth: near over the distance)
};
#include "run_place.glsl"
#ifdef PATTERNED
#define PATTERN_BINDING 6
#include "pattern.glsl"
#include "pattern_mark.glsl"
#endif

// Whether the sun reaches `depth` at `at` (in texels), taken between the four texels about it.
float reaches(sampler2D map, vec2 at, float depth) {
    vec2 t = at - 0.5;
    vec2 i = floor(t);
    vec2 f = t - i;
    // (All four at once, from the corner they share; past the edge, the map's last.)
    vec4 four = textureGather(map, (i + 1.0) / vec2(textureSize(map, 0)));
    vec4 lit = vec4(lessThanEqual(four, vec4(depth)));
    return mix(mix(lit.w, lit.z, f.x), mix(lit.x, lit.y, f.x), f.y);
}

float sunshine(sampler2D map, vec3 p, float bias) {
    vec2 at = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5) * vec2(textureSize(map, 0));
    float depth = p.z + bias;
#ifdef SHARP
    return smoothstep(0.25, 0.75, reaches(map, at, depth));
#else
    if (soft <= 0.0)
        return smoothstep(0.25, 0.75, reaches(map, at, depth));
    float sum = 0.0;
    [[dont_unroll]] for (int i = 0; i < 9; ++i)
        sum += reaches(map, at + vec2(i % 3 - 1, i / 3 - 1) * soft, depth);
    return sum / 9.0;
#endif
}

#ifndef SHARP
// How much of a lamp `away` from the point reaches it past what its map holds nearer the lamp.
float unshaded(sampler2D map, mat4 to_map, float texel, float away, vec3 n) {
    // (Looked up as much farther out along the normal as a soft edge looks farther to its sides, so
    // that a face steep to the lamp does not shade itself.)
    vec4 p = to_map * vec4(at_point + n * (1.5 * (1.0 + soft) * texel * away), 1.0);
    // (Behind the lamp, or beside its cone, it holds nothing.)
    if (p.w <= 0.0 || max(abs(p.x), abs(p.y)) >= p.w)
        return 1.0;
    vec3 at = p.xyz / p.w;
    return sunshine(map, at, at.z * texel);
}
#endif

// How brightly the face's shine shows light from `way` (of length 1), seen from `to_eye`: nothing,
// a third or whole. The more it shines the smaller the glint.
float glint(vec3 n, vec3 way, vec3 to_eye) {
    vec3 between = way + to_eye;
    float size = length(between);
    if (size <= 0.0 || dot(n, way) <= 0.0)
        return 0.0;
    float s = pow(max(dot(n, between) / size, 0.0), mix(24.0, 160.0, eye.w));
    return smoothstep(0.12, 0.18, s) / 3.0 + smoothstep(0.45, 0.55, s) * 2.0 / 3.0;
}

// What the lamps add here: the colour of their light in `glow`, and its amount; and their glints
// in `caught`.
float lamplight(vec3 n, vec3 to_eye, out vec3 glow, out vec3 caught) {
    glow = vec3(0.0);
    caught = vec3(0.0);
    float amount = 0.0;
    [[dont_unroll]] for (int i = 0; i < lamps; ++i) {
        vec3 way = lamp_at[i].xyz - at_point;
        // (What it does not reach, and a face turned from it, is told before anything dear.)
        float near = 1.0 - dot(way, way) / (lamp_at[i].w * lamp_at[i].w);
        float towards_it = dot(n, way);
        if (near <= 0.0 || towards_it <= 0.0)
            continue;
        float away = length(way);
        way /= away;
        towards_it /= away;
        float a = near * near * towards_it * lamp_colour[i].w;
        if (lamp_facing[i].w > -1.0)
            // (A cone fades all the way from its middle to its edge.)
            a *= smoothstep(lamp_facing[i].w, 1.0, dot(-way, lamp_facing[i].xyz));
        if (a <= 0.0)
            continue;
#ifndef SHARP
        if (i == int(thrown.x))
            a *= mix(1.0, unshaded(lamp_map0, to_lamp_map[0], lamp_texel.x, away, n), thrown.z);
        else if (i == int(thrown.y))
            a *= mix(1.0, unshaded(lamp_map1, to_lamp_map[1], lamp_texel.y, away, n), thrown.w);
#endif
        glow += lamp_colour[i].rgb * a;
        amount += a;
        // (As bright as the light there is, whichever way the face is turned to it.)
        if (eye.w > 0.0)
            caught += lamp_colour[i].rgb *
                      (glint(n, way, to_eye) * min(a / max(towards_it, 0.05), 1.0));
    }
    return amount;
}

#ifdef CUTOUT
// How much the mesh's picture covers at a place on it (a marking has its place where it has none).
float covered(vec2 at) {
#ifdef PATTERNED
    if (marked == 1)
        return 1.0;
#endif
    return texture(picture, at).a;
}
#endif

void main() {
#ifdef CUTOUT
    if (covered(uv) * colour.a < cutoff)
        discard;
#endif
#ifdef PATTERNED
    vec4 found = pattern_here();
    vec4 over = laid_over(found, marking_here(uv));
#endif
    float lit = 1.0;
    if (towards > 0.0) {
        if (max(abs(in_map0.x), abs(in_map0.y)) < 0.99)
            lit = sunshine(map0, in_map0, bias.x);
        else if (max(abs(in_map1.x), abs(in_map1.y)) < 0.99)
            lit = sunshine(map1, in_map1, bias.y);
        else if (max(abs(in_map2.x), abs(in_map2.y)) < 1.0)
            lit = sunshine(map2, in_map2, bias.z);
    }
    float sun = max(towards, 0.0) * lit * share;
    vec3 n = normalize(at_normal);
    vec3 to_eye = eye.w > 0.0 ? normalize(eye.xyz - at_point) : vec3(0.0);
    // (The light from the eye and the sun's do not add up: the stronger is taken.)
    float seen = light_way.w > 0.0
                     ? light_way.w * max(dot(n, normalize(eye.xyz - at_point)), 0.0)
                     : 0.0;
    vec3 glow, caught;
    float lamp = lamplight(n, to_eye, glow, caught);
    if (eye.w > 0.0) {
        caught *= glints.y;
        if (sun > 0.0)
            caught += vec3(glint(n, light_way.xyz, to_eye) * lit * share * glints.x);
        caught = min(caught * eye.w, vec3(1.0));
    }
    if (steps > 0) {
        int at = 0;
        float t = max(sun * turned, max(fill, seen));
        if (steps > 1 && t > 0.0)
            at = 1 + min(steps - 2, int(floor(t * float(steps - 1))));
        // The sun takes the run's steps. A lamp moves evenly from that step towards the brighter
        // ones, so its light fades out with no edge where a step would change.
        float base = float(at);
        if (evenly == 1) {
            // (In shadow it is taken back to where the night begins: see run_place.)
            float even = mix(-0.5 / float(max(steps - 1, 1)), towards * turned,
                             towards > 0.0 ? lit * share : share);
            base = run_place(steps, fill > 0.0 ? max(even, fill) : even);
        }
        float along = min(base + lamp * float(steps - 1), float(max(steps - 1, 0)));
        // (The run's own colour, tinted a little by a lamp near by.)
#ifdef PATTERNED
        vec3 c = over_run(run_moved(along, pattern_detail(found, max(t, along / float(steps)))), over);
#else
        int low = int(along);
        vec3 c = mix(run[low].rgb, run[min(low + 1, steps - 1)].rgb, along - float(low));
#endif
        if (lamp > 0.0)
            c = mix(c, glow / lamp, min(lamp * 0.2, 0.2));
        c = mix(c, run[steps - 1].rgb, max(caught.r, max(caught.g, caught.b)));
        colour_out = vec4(c, 1.0);
        return;
    }
#ifdef PATTERNED
    vec4 c = marked == 1 ? colour : texture(picture, uv) * colour;
    c.rgb = (c.rgb * (1.0 - over.a) + over.rgb) * (1.0 + pattern_detail(found, 1.0));
#else
    vec4 c = texture(picture, uv) * colour;
#endif
#ifdef CUTOUT
    c.a = 1.0;
#endif
    vec3 shown = min(c.rgb * (vec3(min(ambient + max(diffuse * sun, seen), 1.0)) + glow) + glow * 0.06,
                     vec3(1.0));
    colour_out = vec4(shown + caught * (vec3(1.0) - shown), c.a);
}
