#pragma once
// What a game's `content/lighting.json` says: that its 3D pictures are to be lit, and how strongly
// (see `games/wide/supply/lighting_json.h`). The packs' 3D scenes are drawn by it on a graphics card.

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// A lamp on a model (`content/model_looks.json`), in the model's own units, x to its right, y
/// ahead and z up.
struct model_light {
    std::string id;
    std::array<float, 3> at{};
    std::array<std::uint8_t, 3> colour{255, 255, 255};
    float reach = 0;
    int strength = 100; ///< per cent
    float cone = 0;     ///< degrees to each side of `facing` that it shines (0: all round)
    std::array<float, 3> facing{};
    float halo = 0; ///< the radius of the glowing bead drawn at it (0: none)
    friend bool operator==(const model_light&, const model_light&) = default;
};

/// The lamps of models, by a model's name (a mesh's name, or `<set>:<mesh>`).
using model_lights = std::map<std::string, std::vector<model_light>>;

/// The strengths of a game's lighting, each in per cent from 0 to 200, where 100 is the usual look.
struct pack_lighting {
    int sun = 100;         ///< the light of the sun
    int shade = 100;       ///< how dark it is where the sun does not reach
    int lamps = 100;       ///< the light of lamps
    int shine = 100;       ///< how much smooth surfaces catch the light
    int particles = 100;   ///< how many particles there are
    int shadow_edge = 100; ///< how soft the edges of shadows are
    /// Models (`<set>:<mesh>`) that keep their own light: the sun neither lights them nor has them
    /// throw shadows (a world or a sun that stands in a scene as a body).
    std::vector<std::string> own_light;
    /// The way to the sun (the world's axes; all zero: none) where the system shows no sun.
    std::array<int, 3> sun_from{};
    /// The lamps of the models (from `content/model_looks.json`).
    model_lights looks;
};

} // namespace starspeed::games::supply
