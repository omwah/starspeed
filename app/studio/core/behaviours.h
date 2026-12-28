#pragma once
// The behaviours a pack's ships can have (`starspeed.behaviours`, the files of the pack's
// `scripts/behaviours/`), read by running them in a Lua state of the studio's own that has nothing
// of the game, and which of them each kind of ship has and could have. The library the game's
// scripts use judges it, so what is refused here is what would stop them.

#include "games/common/combat/fleet_ships.h"
#include "studio/core/held_game.h"
#include "studio/core/project.h"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::studio {

/// `behaviours`: every one, in the order registered, as `{name, version, title, about, needs,
/// params: [{name, type, title, about, default, min, max, unit, around, choices}]}`. Those that
/// the ships' file makes of phases come last, named `built.` and their name there, and have `odd`:
/// what is odd about the behaviour whichever ship has it, a list of sentences.
///
/// `peoples`: by name, for a people any of whose ships has a behaviour: `ships`, by kind `{name,
/// version, values, notes}`, the values with those left out; `wrong`, by kind a sentence for each
/// that cannot behave as the file says (a script that flies its ships so does not start then, and
/// the game cannot be read: this is told of a pack whose script does not); and `can`, by kind a
/// list of
/// `{name, version, values}` with the values that must be said for that ship, or `why` it cannot
/// have the behaviour and what it `lacks`, where it is that (`fit_each` of the library).
///
/// `unread`: a sentence for each file that does not run, or does more than register behaviours.
/// What the other files have is told all the same.
///
/// `ships` are the ships to tell of: those of `game`, or as a change would have them.
core::result<nlohmann::ordered_json> read_behaviours(const project& pack, const held_game& game,
                                                     const games::combat::fleet_ships& ships);

/// Whether any ship of the people has a behaviour in the file. (The others are the script's alone,
/// whatever lies in the pack's scripts/behaviours/.)
bool flown_by_behaviours(const games::combat::fleet_people& people);

/// The behaviour `name` of `version` in the list `behaviours` (null: it is not there); `version` 0
/// is the newest there is.
const nlohmann::ordered_json* behaviour_of(const nlohmann::ordered_json& behaviours,
                                           const std::string& name, int version = 0);

/// The sentences of `unread` in one, each after a space (empty: every file was read).
std::string unread_words(const nlohmann::ordered_json& reading);

/// What a behaviour needs of a ship, a sentence for each thing.
std::vector<std::string> needs_words(const nlohmann::ordered_json& behaviour);

} // namespace starspeed::studio
