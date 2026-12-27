#pragma once
// What a game's `content/lighting.json` says: that its 3D pictures are to be lit, and how strongly
// (see `games/wide/supply/lighting_json.h`). The packs' 3D scenes are drawn by it on a graphics card.

#include <array>
#include <cstdint>
#include <map>
#include <optional>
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

/// How a part of a model looks: the part of it that has one material.
struct part_look {
    int shine = 0; ///< how much it catches the light, 0 (dull) to 100
    friend bool operator==(const part_look&, const part_look&) = default;
};

/// The looks of models' parts: by a model's name, as above, and a material's name in the model.
using model_parts = std::map<std::string, std::map<std::string, part_look>>;

/// What `content/model_looks.json` gives.
struct model_looks {
    model_lights lamps;
    model_parts parts;
};

/// What `looks` holds for the model `<set>:<mesh>`: under that name, else under the mesh's name
/// alone (null: nothing).
template <class Look>
const Look* look_of(const std::map<std::string, Look>& looks, const std::string& model) {
    auto at = looks.find(model);
    if (at == looks.end())
        if (const auto colon = model.find(':'); colon != std::string::npos)
            at = looks.find(model.substr(colon + 1));
    return at == looks.end() ? nullptr : &at->second;
}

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

/// What one 3D scene has otherwise than its pack's lighting (its set file's `light`): each where
/// it is given.
struct scene_light {
    std::optional<int> sun, shade, lamps, shine, particles, shadow_edge;
    std::optional<std::array<int, 3>> sun_from;
    /// Lays it over the pack's.
    void over(pack_lighting& of) const {
        of.sun = sun.value_or(of.sun);
        of.shade = shade.value_or(of.shade);
        of.lamps = lamps.value_or(of.lamps);
        of.shine = shine.value_or(of.shine);
        of.particles = particles.value_or(of.particles);
        of.shadow_edge = shadow_edge.value_or(of.shadow_edge);
        of.sun_from = sun_from.value_or(of.sun_from);
    }
    friend bool operator==(const scene_light&, const scene_light&) = default;
};

} // namespace starspeed::games::supply
