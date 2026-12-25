#pragma once
// The movements a pack's timelines can use: the program's own (`starspeed.movements`) and those
// of the pack's `scripts/movements/`, read by running them in a Lua state of the studio's own that
// has nothing of the game.

#include "studio/core/project.h"

#include <nlohmann/json.hpp>

namespace starspeed::studio {

/// Every movement: `[{name, version, title, moves, params: [{name, type, default, min, max,
/// optional}]}]` in the order registered; `moves` is "body" or "camera". An error where a file of
/// the pack's does not run, or does more than register movements.
core::result<nlohmann::ordered_json> movement_list(const project& pack);

} // namespace starspeed::studio
