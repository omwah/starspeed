#pragma once
// The behaviours a pack's ships can have (`starspeed.behaviours`, the files of the pack's
// `scripts/behaviours/`), read by running them in a Lua state of the studio's own that has nothing
// of the game, and which of them each kind of ship has and could have. The library the game's
// scripts use judges it, so what is refused here is what would stop them.

#include "games/common/combat/fleet_ships.h"
#include "studio/core/project.h"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::studio {

/// `behaviours`: every one, in the order registered, as `{name, version, title, about, needs,
/// params: [{name, type, title, about, default, min, max, unit, around, choices}]}`.
///
/// `peoples`: by name, for a people any of whose ships has a behaviour, `why`, a sentence, where
/// its ships cannot behave as they say; else `ships`, by kind `{name, version, values, notes}`,
/// the values with those left out; and `can`, by kind a list of `{name, version, values}` with the
/// values that must be said for that ship, or `why` it cannot have the behaviour.
///
/// An error where a file of the pack's does not run, or does more than register behaviours.
core::result<nlohmann::ordered_json> read_behaviours(const project& pack,
                                                     const games::combat::fleet_ships& ships);

/// The behaviour `name` of `version` in the list `behaviours` (null: it is not there); `version` 0
/// is the newest there is.
const nlohmann::ordered_json* behaviour_of(const nlohmann::ordered_json& behaviours,
                                           const std::string& name, int version = 0);

/// What a behaviour needs of a ship, a sentence for each thing.
std::vector<std::string> needs_words(const nlohmann::ordered_json& behaviour);

} // namespace starspeed::studio
