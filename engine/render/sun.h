#pragma once
/// A view lit by one sun, with shadows: what a screen tells a painter of meshes (`sun_light`), and
/// what that painter tells the GPU (`sun_pass`). Only a GPU draws by it; a painter that works in
/// software keeps the view's own light. Nothing of it is read back into a game.

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::render {

/// The sun of a view. Its axes are those the places of the objects drawn are given in.
struct sun_light {
    std::array<double, 3> toward{}; ///< the way to the sun, of length 1
    /// Where the eye is (the objects are placed from it): by it the shadows' texels are held still
    /// in the world as the eye moves.
    std::array<double, 3> eye{};
    float ambient = 0.12f; ///< the light where the sun does not reach
    float diffuse = 0.88f; ///< what facing the sun adds
    float turned = 1.0f;   ///< how far a face of a colour run is taken along it, facing the sun
    float fill = 0.0f;     ///< how far along it a face in shade still is (0: its first colour)
    int map_size = 1024;   ///< the pixels of each side of a shadow map
    float soft = 0.0f;     ///< texels the edges of shadows are spread over (0: sharp)
};

/// The shadow maps of a picture, the sharpest first: one tight round the small craft nearest in
/// the picture, one round what lies ahead of the eye, one round everything that throws a shadow.
inline constexpr int sun_maps = 3;

/// A mesh that throws a shadow: where it lies in each of the shadow maps.
struct sun_caster {
    int mesh = -1;
    /// Model to the map's clip space, column-major: x and y across the map, z 1 nearest the sun.
    std::array<std::array<float, 16>, sun_maps> in_map{};
    unsigned maps = (1u << sun_maps) - 1; ///< bit n: it falls inside map n, and is drawn there
};

/// What the draws of one picture lit by a sun share: the shadow maps' contents.
struct sun_pass {
    std::uint64_t number = 0; ///< no two passes of a run have the same (0: never used)
    int map_size = 1024;
    float diffuse = 0.88f, turned = 1.0f, soft = 0.0f, fill = 0.0f;
    std::array<float, sun_maps> bias{}; ///< of each map, in its depth
    /// The map that serves as map n: itself, or an earlier one that covers the same, which is
    /// then drawn once for both.
    std::array<int, sun_maps> map_of{0, 1, 2};
    std::vector<sun_caster> casters; ///< none: there are no shadows, and no map is drawn
};

/// A lamp that lights the bodies near it, in the axes the places of the objects drawn are given in
/// and from the eye. It throws no shadow.
struct lamp {
    std::array<double, 3> at{};
    std::array<float, 3> colour{1, 1, 1}; ///< 0 to 1
    float reach = 0;                      ///< nothing farther than this from it is lit
    float strength = 1;
    std::array<float, 3> facing{}; ///< the way a cone points, of length 1
    float cone_cos = -2;           ///< the cosine of a cone's half angle (below -1: all round)
};

/// The most lamps that light a picture, and one body in it (see `lamp_set`).
inline constexpr int most_lamps = 32;
inline constexpr int lamps_a_body = 8;

/// The lamps that light one body, in the model's own axes and units.
struct lamp_set {
    int count = 0;
    std::array<std::array<float, 4>, lamps_a_body> at_reach{}, colour_strength{}, facing_cone{};
};

} // namespace starspeed::render
