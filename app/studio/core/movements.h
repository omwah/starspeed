#pragma once
// The movements a pack's timelines can use: the program's own (`starspeed.movements`) and those
// of the pack's `scripts/movements/`, read by running them in a Lua state of the studio's own that
// has nothing of the game.

#include "studio/core/project.h"

#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::studio {

/// Every movement: `[{name, version, title, moves, params: [{name, type, default, min, max,
/// optional}]}]` in the order registered; `moves` is "body" or "camera". An error where a file of
/// the pack's does not run, or does more than register movements.
core::result<nlohmann::ordered_json> movement_list(const project& pack);

/// The values `movement` (one of the list) starts with when it is first put on the body `body` of
/// the set file `set`, or on the camera (`body` empty).
nlohmann::ordered_json first_values(const nlohmann::ordered_json& movement,
                                    const nlohmann::ordered_json& set, const std::string& body);

} // namespace starspeed::studio
