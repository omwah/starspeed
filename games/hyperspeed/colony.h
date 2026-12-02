#pragma once
/// The installations the Humans of Hyperspeed's third cluster ask the ship to help build: five of
/// them, each needing some resources from the hold and some spare parts. Everything is kept in the
/// world's variables, which the graph's actions (`colony:...`) read and change.

#include "games/common/world/species_vars.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace starspeed::games::hyperspeed {

/// Runs the colony action named (without the `colony:` in front):
///   visit              counts the call, and gives the ship what the finished installations give
///   check              marks which installations have all they need
///   offer:P            sets `colony.give_resources` and `colony.give_parts`: whether installation
///   P can be given any figures:P          sets `colony.figure.0..` to what installation P still
///   lacks resources:P        gives installation P what the hold has of the resources it lacks
///   parts:P            the same for its spare parts
///   delivered          sets `colony.figure.0..3` to the metal, organics, radioactives and water
///   handed over recover:KIND       takes back all of one resource (`metal`, `organics`,
///   `radioactives`, `water`)
/// Returns false for a name it does not know.
bool colony_action(std::string_view action, std::map<std::string, std::int64_t>& variables,
                   const common::species_vars& species);

} // namespace starspeed::games::hyperspeed
