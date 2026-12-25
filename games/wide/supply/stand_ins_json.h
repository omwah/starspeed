#pragma once
// What a game shows in place of its pictures, terrains and models as it goes on, in JSON.

#include "core/error.h"
#include "games/common/supply/stand_ins.h"

#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// Reads a game's stand-ins from `text` (the file named `where`):
///
///     {"terrains": {"bridge": {"var": "mod.my-game.lit", "of": ["bridge", "bridge_lit"]}}}
///
/// under `pictures`, `terrains` and `models`, each an object of the names stood in for. A key it
/// does not know, a value of another kind, or an empty list is refused, naming `where` and the
/// place.
core::result<stand_ins> read_stand_ins_json(std::string_view text, const std::string& where);

} // namespace starspeed::games::supply
