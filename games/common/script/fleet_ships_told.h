#pragma once

#include "games/common/combat/fleet_ships.h"

#include <nlohmann/json.hpp>

namespace starspeed::games::script {

/// The ships of a people as `starspeed.fleet_ships` gives them to a script: every number of each
/// kind and of its weapons, and its behaviour where it has one.
nlohmann::json fleet_ships_told(const combat::fleet_people& people);

/// The behaviours made of phases as `starspeed.behaviours` takes them: `behaviours`, by name, with
/// every value of every phase, and `damage_per_hull`, by which what is left of a hull is told.
/// Null where there are none.
nlohmann::json built_behaviours_told(const combat::built_behaviours& all, int damage_per_hull);

} // namespace starspeed::games::script
