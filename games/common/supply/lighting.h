#pragma once
// What a game's `content/lighting.json` says: that its 3D pictures are to be lit, and how strongly
// (see `games/wide/supply/lighting_json.h`). The packs' 3D scenes and flight are drawn by it on a
// graphics card.

#include "games/common/supply/textures.h"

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
    /// The part of the model it is fixed to and goes with where a 3D scene moves that (empty: the
    /// model itself). `at` and `facing` are as the model stands at rest.
    std::string node;
    friend bool operator==(const model_light&, const model_light&) = default;
};

/// The lamps of models, by a model's name (a mesh's name, or `<set>:<mesh>`).
using model_lights = std::map<std::string, std::vector<model_light>>;

/// How a part of a model looks: the part of it that has one material.
struct part_look {
    int shine = 0; ///< how much it catches the light, 0 (dull) to 100
    /// Of glass: how much of what is behind it its colour covers, looked at straight on, in per
    /// cent (0: it is no glass).
    int glass = 0;
    std::optional<texture_look> texture; ///< what it wears (none: nothing is said of it)
    friend bool operator==(const part_look&, const part_look&) = default;
};

/// The looks of models' parts: by a model's name, as above, and a material's name in the model.
using model_parts = std::map<std::string, std::map<std::string, part_look>>;

/// A kind of particles (`content/particles.json`).
struct particle_effect {
    enum class shape { dot, streak, puff };
    shape form = shape::dot;
    /// Its colours over its life, each for the same share of it.
    std::vector<std::array<std::uint8_t, 3>> colours;
    std::array<float, 2> size{1, 1}; ///< its radius as it leaves and as it ends, in units
    float length = 0;                ///< how far a streak's tail lies behind its head, in units
    float life = 1;                  ///< seconds
    std::array<float, 2> speed{};    ///< the least and the most it leaves with, units a second
    float spread = 0;                ///< degrees to each side of the way it leaves
    float rate = 0;                  ///< how many leave a second, steadily
    float gusts =
        0;         ///< the times a second it may start or stop leaving, on for a third (0: steady)
    int burst = 0; ///< how many leave at once in a burst
    int strength = 100; ///< how much it covers what is behind it, per cent
    /// The first and the last part of its life, in per cent, over which it comes up and thins out.
    std::array<int, 2> fade{0, 50};
    /// What the air of a room does to it (space has none, and a 3D scene leaves these out): how
    /// much faster it falls each second, in units a second (below 0: it rises); how quickly the air
    /// stops it, the part of its speed lost each second as it begins; and how far it wanders to
    /// each side, in units.
    float fall = 0, drag = 0, sway = 0;
    /// Whether it says anything of the air.
    bool in_air() const { return fall != 0 || drag != 0 || sway != 0; }
    friend bool operator==(const particle_effect&, const particle_effect&) = default;
};

/// The kinds of particles of a game, by name.
using particle_effects = std::map<std::string, particle_effect>;

/// A place on a model particles leave from (`content/model_looks.json`), in the model's units, x to
/// its right, y ahead and z up.
struct model_emitter {
    std::string id;
    std::string effect; ///< its name among the `particle_effects`
    std::array<float, 3> at{}, facing{};
    /// The nozzle about `at`, square to `facing`, that they leave from anywhere in: how far it
    /// reaches to each side (level on the model) and up and down, in units (0: all from `at`).
    std::array<float, 2> nozzle{};
    bool square_nozzle = false; ///< it has corners (else it is round)
    bool drive = false;         ///< as strong as the drive burns
    /// The hull's damage, in per cent, it begins at (none: it runs from the start). In a 3D scene
    /// one with this is off until the script turns it on.
    std::optional<int> from_damage;
    std::string node; ///< the part of the model it is fixed to (as `model_light::node`)
    friend bool operator==(const model_emitter&, const model_emitter&) = default;
};

/// The emitters of models, by a model's name as the lamps are.
using model_emitters = std::map<std::string, std::vector<model_emitter>>;

/// What `content/model_looks.json` gives.
struct model_looks {
    model_lights lamps;
    model_parts parts;
    model_emitters emitters;
    model_marks marks;
    model_areas areas;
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
    /// `shade` for the flight, which has a lighter one, so that a ship in it is easy to see: a 3D
    /// scene has none of it.
    int flight_shade = 100;
    int people_shadow = 100; ///< the shadows under the feet of the people of rooms
    int people_light = 100;  ///< the light of the rooms' lamps on them
    /// Models (`<set>:<mesh>`) that keep their own light: the sun neither lights them nor has them
    /// throw shadows (a world or a sun that stands in a scene as a body).
    std::vector<std::string> own_light;
    /// The way to the sun (the world's axes; all zero: none) where the system shows no sun.
    std::array<int, 3> sun_from{};
    /// The lamps of the models (from `content/model_looks.json`).
    model_lights looks;
    /// The kinds of particles (`content/particles.json`), and where on the models they leave from
    /// (`content/model_looks.json`).
    particle_effects effects;
    model_emitters emitters;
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
