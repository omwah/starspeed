#pragma once

#include "games/common/combat/built_behaviours.h"

#include <nlohmann/json.hpp>

namespace starspeed::games::common {

/// Reads the behaviours made of phases (`behaviours` in `rules/fleet_ships.json`). Whatever is
/// taken can be flown: every phase is a known one, every value in its range and every end leads to
/// a phase there is. Throws std::runtime_error with a sentence that says what is wrong and where.
combat::built_behaviours read_built_behaviours(const nlohmann::json& entry);

} // namespace starspeed::games::common
