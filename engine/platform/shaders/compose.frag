#version 450
// A frame told in its layers (render::frame) made into its picture, a pixel of it each time, as
// the software executor makes it (render::execute_software): the under planes; the meshes' layer
// laid on them where it is drawn (a partly clear pixel of it blended with what is under it, in the
// palette in force when the layer was put in, in whole numbers as the processor does it); then
// what each pixel of the over planes holds of its own; each pixel shown in its palette colour or
// its own. The colours laid partly over pixels that held nothing of their own (render::cover
// blends) are laid on after this by the GPU's blending, over the colour written here.
//
// Every plane is read by texelFetch from a texture of whole numbers (R8_UINT, R8G8B8A8_UINT): no
// sampler rounds an index.
//
// The meshes' layer is either the plane sent (`meshes`, the layer drawn on the processor) or the
// one the GPU drew in the same command buffer (`drawn`, R8G8B8A8_UNORM, of the layer's own size:
// read by texelFetch, each 8-bit value comes back whole). A pixel the GPU drew is laid on opaque,
// whatever its alpha, as a layer drawn by the GPU and read back is laid over the screen's layer;
// but the mean of a layer's several samples (average.frag) by its alpha, as the plane sent is. The
// particles of a layer drawn (`particles`, of its size, as particle.frag left them) are laid over it
// first, as lay.frag lays them: the pixel then covers what is under it by its share.
//
// The brushes (render::world_brushes, render::effect_brushes) are strokes the GPU drew in the same
// command buffer on targets of the picture's size (`world`, `effects`: R8G8B8A8_UNORM, the colour
// times the coverage and the coverage). A pixel of the under planes left open for the world's
// brushes (its mark 0, its colour wholly clear) shows its index's colour with the world's strokes
// laid over it; the effects are laid over the meshes, under the over planes.
// A layer of palette indices alone (render::mesh_layer::indices_only), drawn or sent, holds an index
// in each pixel's red: it is laid on the under planes as an index, shown in the frame's palette with
// what else is drawn by index, as the processor lays it.

layout(set = 2, binding = 0) uniform usampler2D under_index;
layout(set = 2, binding = 1) uniform usampler2D under_marks;
layout(set = 2, binding = 2) uniform usampler2D under_colour;
layout(set = 2, binding = 3) uniform usampler2D meshes;
layout(set = 2, binding = 4) uniform usampler2D over_index;
layout(set = 2, binding = 5) uniform usampler2D over_marks;
layout(set = 2, binding = 6) uniform usampler2D over_colour;
layout(set = 2, binding = 7) uniform usampler2D covers;
layout(set = 2, binding = 8) uniform usampler2D palettes; // 256 x 2: the frame's, the meshes'
layout(set = 2, binding = 9) uniform sampler2D drawn;     // the layer the GPU drew
layout(set = 2, binding = 10) uniform sampler2D world;    // the world's strokes the GPU drew
layout(set = 2, binding = 11) uniform sampler2D effects;  // the effects' strokes the GPU drew
layout(set = 2, binding = 12) uniform sampler2D particles; // the particles of the layer drawn

layout(set = 3, binding = 0) uniform compose {
    ivec4 meshes_at; // where the layer is drawn on the page: x, y, w, h (w 0: no meshes)
    ivec4 rows;      // the over planes' rows from x to y - 1; z: 0 planes, 1 a colour picture,
                     // 2 an index picture (both in under_colour / under_index alone)
    ivec4 drawn_at;  // x, y: the layer's pixel of the page's (0, 0) (from_x - x, from_y - y);
                     // z: 1 where the layer is `drawn`, 2 where the alpha of that is a share, 0
                     // where it is `meshes`;
                     // w: 1 where the layer holds palette indices (in red)
    ivec4 brushes;   // x: 1 where the under planes have pixels open for the world's brushes;
                     // y: 1 where the world's strokes are drawn in `world`; z: 1 where the
                     // effects' strokes are drawn in `effects`
    ivec4 particles_in; // the pixels of the layer drawn with particles: from x, y to before z, w
};

layout(location = 0) out vec4 colour_out;

// What a pixel shows: its index's colour in palette `row` where it is marked, else its own.
uvec3 shown(uint index, uint mark, uvec3 colour, int row) {
    return mark != 0u ? texelFetch(palettes, ivec2(int(index), row), 0).rgb : colour;
}

// `under` with a target's strokes laid over it (their colour times their coverage, and the
// coverage), rounded to whole numbers.
uvec3 laid(vec4 strokes, uvec3 under) {
    return uvec3(min(round(strokes.rgb * 255.0 + vec3(under) * (1.0 - strokes.a)), vec3(255.0)));
}

void put(uvec3 colour) {
    colour_out = vec4(vec3(colour) / 255.0, 1.0);
}

void main() {
    const ivec2 p = ivec2(gl_FragCoord.xy);
    if (rows.z == 1) {
        put(texelFetch(under_colour, p, 0).rgb);
        return;
    }
    uint index = texelFetch(under_index, p, 0).r;
    if (rows.z == 2) {
        put(texelFetch(palettes, ivec2(int(index), 0), 0).rgb);
        return;
    }
    uint mark = texelFetch(under_marks, p, 0).r;
    const uvec4 own = texelFetch(under_colour, p, 0);
    uvec3 colour = own.rgb;
    if (brushes.x == 1 && mark == 0u && own.a == 0u) {
        // (Open for the world's brushes: its index's colour, with theirs over it; then shown as a
        // colour.)
        colour = shown(index, 1u, colour, 0);
        if (brushes.y == 1)
            colour = laid(texelFetch(world, p, 0), colour);
    }
    if (meshes_at.z > 0 && all(greaterThanEqual(p, meshes_at.xy)) &&
        all(lessThan(p, meshes_at.xy + meshes_at.zw))) {
        uvec4 m;
        if (drawn_at.z != 0) {
            const ivec2 at = p + drawn_at.xy;
            vec4 d = texelFetch(drawn, at, 0);
            if (d.a > 0.0 && drawn_at.z == 1)
                d.a = 1.0;
            if (all(greaterThanEqual(at, particles_in.xy)) && all(lessThan(at, particles_in.zw))) {
                const vec4 over = texelFetch(particles, at, 0);
                if (over.a > 0.0) {
                    const float left = d.a * (1.0 - over.a);
                    const float whole = over.a + left;
                    d = vec4((over.rgb + d.rgb * left) / whole, whole);
                }
            }
            m = uvec4(round(d * 255.0));
        } else {
            m = texelFetch(meshes, p, 0);
        }
        if (drawn_at.w == 1) {
            // (Indices, as the original games' models drawn as meshes.)
            if (m.a != 0u) {
                index = m.r;
                mark = 1u;
                m.a = 0u;
            }
        } else if (m.a == 255u) {
            colour = m.rgb;
        } else if (m.a != 0u) {
            const uvec3 under = shown(index, mark, colour, 1);
            colour = (m.rgb * m.a + under * (255u - m.a) + 127u) / 255u;
        }
        if (m.a != 0u) {
            index = 0u;
            mark = 0u;
        }
    }
    if (brushes.z == 1) {
        const vec4 e = texelFetch(effects, p, 0);
        if (e.a > 0.0) {
            colour = laid(e, shown(index, mark, colour, 0));
            index = 0u;
            mark = 0u;
        }
    }
    uint held = 0u;
    if (p.y >= rows.x && p.y < rows.y)
        held = texelFetch(covers, p, 0).r;
    // (1: its index and mark; 2: colours waiting on what is under it; 3: those, then its index and
    // mark; 4: all of itself.)
    if (held == 1u || held == 3u || held == 4u) {
        const uint over_mark = texelFetch(over_marks, p, 0).r;
        if (over_mark != 0u) {
            put(texelFetch(palettes, ivec2(int(texelFetch(over_index, p, 0).r), 0), 0).rgb);
            return;
        }
        if (held == 4u) {
            put(texelFetch(over_colour, p, 0).rgb);
            return;
        }
        if (held == 1u) {
            // (Its index and mark taken, its colour left: the colour under it is shown.)
            put(colour);
            return;
        }
    }
    put(shown(index, mark, colour, 0));
}
