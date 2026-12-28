#pragma once
// The kinds of particles a pack has (`content/particles.json`) and what gives them off, as the
// studio's commands and its window look at them.

#include "games/common/supply/lighting.h"
#include "studio/core/project.h"

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace starspeed::studio {

inline constexpr const char* particles_file = "content/particles.json";
inline constexpr const char* fight_effects_file = "rules/fight_effects.json";

/// The emitters one model and one room may have.
inline constexpr std::size_t emitters_a_model = 32, emitters_a_room = 64;

/// The kinds of particles of the pack, with the changes held (none where it has no such file).
core::result<games::supply::particle_effects> particles_of(const project& pack);

/// What names a kind of particles.
struct particle_users {
    std::vector<std::string> models;  ///< the models with an emitter of it, as the looks have them
    std::vector<std::string> rooms;   ///< the rooms with one
    std::vector<std::string>
        scripts; ///< the scripts, and the fights' effects, that let off a burst
    bool emitted() const { return !models.empty() || !rooms.empty(); }
    bool none() const { return !emitted() && scripts.empty(); }
};

/// What names each kind, by the kind's name. A name a script puts together as it runs is not found.
core::result<std::map<std::string, particle_users>> users_of_particles(const project& pack);

/// The first kind an emitter can give off: one with a `rate`, and for a model (not `in_air`) one
/// that says nothing of the air where there is any such (empty: there is none).
std::string first_steady(const games::supply::particle_effects& kinds, bool in_air);

/// The most particles a second the slider offers for a kind that lasts `life` seconds: to three
/// places that count, and never more than the game takes.
double most_rate(float life);

/// `name` as the studio may name new particles after it: small letters, digits and '_', at most
/// 24, beginning with a letter ("particles" where nothing of it is left).
std::string plain_particles(const std::string& name);

/// Why an emitter cannot give off the kind `name` (empty: it can).
std::string why_not_steady(const games::supply::particle_effects& kinds, const std::string& name);

} // namespace starspeed::studio
