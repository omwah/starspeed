#pragma once
// Reads a pack's `content/lighting.json`, by which it asks for lighting, and its
// `content/model_looks.json`, which puts lamps and emitters of particles on its models and has
// parts of them shine, and its `content/particles.json`, the kinds of particles.

#include "core/error.h"
#include "games/common/supply/lighting.h"

#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The path of the record in a pack. A pack without the file is drawn without lighting.
inline constexpr std::string_view lighting_path = "content/lighting.json";

/// Reads the lighting from `text` (the JSON of `file`, which errors name). `{}` is the usual look.
/// Refused: text that is not a JSON object, keys the file does not know, strengths that are not
/// whole numbers from 0 to 200, an `own_light` that is not a list of `<set>:<mesh>` names, and a
/// `sun_from` that is not three whole numbers, not all zero.
core::result<pack_lighting> read_lighting_json(std::string_view text, const std::string& file);

/// The path of the models' looks in a pack.
inline constexpr std::string_view looks_path = "content/model_looks.json";

/// The most lamps one model may carry.
inline constexpr std::size_t most_model_lights = 32;

/// Reads the lamps and emitters of models and how their parts look from `text` (the JSON of `file`,
/// which errors name). Refused: what is not of the file's form, with what is accepted.
core::result<model_looks> read_model_looks_json(std::string_view text, const std::string& file);

/// The path of the kinds of particles in a pack.
inline constexpr std::string_view particles_path = "content/particles.json";

/// The most emitters one model may carry, and the most particles one emitter may have alive at once
/// (its rate times its life) or one burst may have.
inline constexpr std::size_t most_model_emitters = 32;
inline constexpr int most_of_an_emitter = 400;

/// Reads the kinds of particles from `text` (the JSON of `file`, which errors name). Refused: what
/// is not of the file's form, with what is accepted.
core::result<particle_effects> read_particles_json(std::string_view text, const std::string& file);

} // namespace starspeed::games::supply
