#version 450
// The mesh painter's fragment shader for a face lit by a sun: as mesh.frag, with the light amount
// taking the sun only where no shadow map holds something nearer it. A face of a colour run takes
// its first entry, its night colour, in shadow. The first (sharpest) map the point lies in is
// read. Lamps add their light to the sun's, on the side of a face turned to them and up to their
// reach, with a faint tint of their colour.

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
layout(set = 3, binding = 0) uniform paint {
    vec4 colour; // the base colour
    vec4 run[8]; // the colour run
    int steps;   // how many of them (0: none)
    float ambient;
    float diffuse;
    float turned; // how far along a run facing the sun takes a face
    float share;  // how much of the sun reaches the body at all
    float soft;  // texels the edges are spread over (0: sharp)
    vec4 bias;   // x, y, z: of each map
    float fill;  // how far along a run a face in shade still is
    int lamps;   // how many lamps light the body
    vec4 lamp_at[8];     // xyz: in model space; w: the reach
    vec4 lamp_colour[8]; // rgb; w: the strength
    vec4 lamp_facing[8]; // xyz: the way a cone points; w: the cosine of its half angle, -2: none
};

// Whether the sun reaches `depth` at `at` (in texels), taken between the four texels about it.
float reaches(sampler2D map, vec2 at, float depth) {
    ivec2 last = textureSize(map, 0) - 1;
    vec2 t = at - 0.5;
    ivec2 i = ivec2(floor(t));
    vec2 f = t - vec2(i);
    float a = texelFetch(map, clamp(i, ivec2(0), last), 0).r > depth ? 0.0 : 1.0;
    float b = texelFetch(map, clamp(i + ivec2(1, 0), ivec2(0), last), 0).r > depth ? 0.0 : 1.0;
    float c = texelFetch(map, clamp(i + ivec2(0, 1), ivec2(0), last), 0).r > depth ? 0.0 : 1.0;
    float d = texelFetch(map, clamp(i + ivec2(1, 1), ivec2(0), last), 0).r > depth ? 0.0 : 1.0;
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float sunshine(sampler2D map, vec3 p, float bias) {
    vec2 at = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5) * vec2(textureSize(map, 0));
    float depth = p.z + bias;
    if (soft <= 0.0)
        return smoothstep(0.25, 0.75, reaches(map, at, depth));
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += reaches(map, at + vec2(x, y) * soft, depth);
    return sum / 9.0;
}

// What the lamps add here: the colour of their light in `glow`, and its amount.
float lamplight(out vec3 glow) {
    glow = vec3(0.0);
    float amount = 0.0;
    vec3 n = normalize(at_normal);
    for (int i = 0; i < lamps; ++i) {
        vec3 way = lamp_at[i].xyz - at_point;
        float away = length(way);
        float near = 1.0 - (away * away) / (lamp_at[i].w * lamp_at[i].w);
        if (near <= 0.0 || away <= 0.0)
            continue;
        way /= away;
        float a = near * near * max(dot(n, way), 0.0) * lamp_colour[i].w;
        if (lamp_facing[i].w > -1.0)
            // (A cone fades all the way from its middle to its edge.)
            a *= smoothstep(lamp_facing[i].w, 1.0, dot(-way, lamp_facing[i].xyz));
        glow += lamp_colour[i].rgb * a;
        amount += a;
    }
    return amount;
}

void main() {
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
    vec3 glow;
    float lamp = lamplight(glow);
    if (steps > 0) {
        int at = 0;
        float t = max(sun * turned, fill);
        if (steps > 1 && t > 0.0)
            at = 1 + min(steps - 2, int(floor(t * float(steps - 1))));
        // The sun takes the run's steps. A lamp moves evenly from that step towards the brighter
        // ones, so its light fades out with no edge where a step would change.
        float along = min(float(at) + lamp * float(steps - 1), float(max(steps - 1, 0)));
        int low = int(along);
        // (The run's own colour, tinted a little by a lamp near by.)
        vec3 c = mix(run[low].rgb, run[min(low + 1, steps - 1)].rgb, along - float(low));
        if (lamp > 0.0)
            c = mix(c, glow / lamp, min(lamp * 0.2, 0.2));
        colour_out = vec4(c, 1.0);
        return;
    }
    vec4 c = texture(picture, uv) * colour;
    colour_out = vec4(min(c.rgb * (vec3(min(ambient + diffuse * sun, 1.0)) + glow) + glow * 0.06,
                          vec3(1.0)),
                      c.a);
}
