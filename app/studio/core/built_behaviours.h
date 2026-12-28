#pragma once
// The behaviours that a pack's rules/fleet_ships.json makes of phases, as the studio tells, starts
// and writes them. What a phase and its ends can be is the game's own list
// (games/common/combat/built_behaviours.h). The commands that change them are in
// built_commands.cpp.

#include "core/error.h"
#include "games/common/combat/fleet_ships.h"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::studio {

/// The behaviour as the file has it (`{title, about, phases, always}`), read by the game's own
/// reader; or why the game would not take it, in a sentence.
core::result<games::combat::built_behaviour> read_built(const std::string& name,
                                                        const nlohmann::ordered_json& behaviour);

/// What the behaviour does, a sentence for each phase and each end that is looked at in all.
std::vector<std::string> built_in_words(const games::combat::built_behaviour& behaviour);

/// A phase of the kind `does` with its usual values, named after what it does, by another name
/// than any of `phases`, and with an end that comes true in a usual fight.
nlohmann::ordered_json new_phase(const std::string& does, const nlohmann::ordered_json& phases);

/// Phases to begin a behaviour with: come near, hold off firing, break away and again; or, for a
/// ship without engines, hold off alone. With `ship`, the distances are within its weapon's reach.
nlohmann::ordered_json first_phases(const games::combat::fleet_ship_kind* ship);

/// The phases as the file has them, each on a line of its own; `indent` is that of the list.
std::string phases_text(const nlohmann::ordered_json& phases, const std::string& indent);
/// The same of a whole behaviour.
std::string built_text(const nlohmann::ordered_json& behaviour, const std::string& indent);

/// A behaviour's name in the file, from `built.jab` or `jab`.
std::string built_name(std::string name);

/// A title as a name of the file: "Jab & run" is "jab_run".
std::string name_from_title(const std::string& title);

} // namespace starspeed::studio
