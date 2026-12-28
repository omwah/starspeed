#pragma once

#include "games/common/combat/fleet_ships.h"

#include <nlohmann/json.hpp>

namespace starspeed::games::script {

/// The ships of a people as `starspeed.fleet_ships` gives them to a script: every number of each
/// kind and of its weapons, and its behaviour where it has one.
nlohmann::json fleet_ships_told(const combat::fleet_people& people);

} // namespace starspeed::games::script
