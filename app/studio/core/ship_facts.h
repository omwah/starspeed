#pragma once
// What the commands of ships tell, worked out from a game already read: for the commands, and for
// a window that shows several of them after one reading.

#include "games/common/combat/fleet_ships.h"
#include "games/common/combat/ship_model.h"
#include "studio/core/fight_values.h"

#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

/// A value of a ship with the group it belongs to.
struct grouped_value {
    std::string group;
    named_value value;
};

// ---- ship_commands.cpp -------------------------------------------------------------------------

/// A new game's ship, answering by the game's own rules; none where the game has the original
/// games' ship.
std::optional<games::combat::declared_ship_model> new_ship(const held_game& game);
/// What the parts of `ship` come to, by the game's own arithmetic.
nlohmann::ordered_json ship_comes_to(const held_game& game,
                                     const games::combat::declared_ship_model& ship);
/// Says what the parts of a new game's ship now come to, where that is another thing than before.
void say_results(data_edit& to, const held_game& before, const held_game& after);
/// The answer of `ship.show`; refused where the ship is the original games'.
core::result<nlohmann::ordered_json> player_ship_shown(const held_game& game);
/// Why `player_top_speed` of rules/fight.json is not set, and what to set in its place.
std::string no_top_speed_words(const held_game& game);
/// The answer of `craft.show`; refused likewise.
core::result<nlohmann::ordered_json> craft_shown(const held_game& game);
/// Every value `ship.set` changes, in the order they are shown.
std::vector<grouped_value> player_ship_values(const held_game& game);
/// Those of them that are numbers of the fights (rules/fight.json, rules/fight_world.json).
std::vector<grouped_value> player_fight_values();
/// Every value `craft.set` changes of the craft `index`, counted from 0.
std::vector<named_value> craft_values_of(const held_game& game, std::size_t index);

// ---- fleet_commands.cpp ------------------------------------------------------------------------

/// The peoples as `fleet.list` tells them.
nlohmann::ordered_json fleets_listed(const held_game& game);
/// The answer of `fleet.show`; without `behaviours` (behaviours.h, `read_behaviours`) only the name
/// of each ship's behaviour is told of it.
core::result<nlohmann::ordered_json>
fleet_shown(const held_game& game, const nlohmann::ordered_json& people,
            const nlohmann::ordered_json* behaviours = nullptr);
/// What of the people's fleets and of the encounters has more ships of a kind than its script takes
/// in `after` and took in `before`, in a sentence (none: nothing). A kind that another goes with
/// may be there once only.
std::optional<std::string> fleets_too_large_now(const studio_session& on, const held_game& before,
                                                const held_game& after, const std::string& people);
/// What a value of a behaviour comes to at the pace of the fights: a distance or a speed that
/// `param` describes (none: it is neither).
std::optional<int> behaviour_value_flown(const held_game& game,
                                         const games::combat::fleet_people& people,
                                         const nlohmann::ordered_json& param,
                                         const nlohmann::ordered_json& value);
/// Every value `fleet.set` changes of one kind of ship of a people that `fleets_listed` calls
/// editable.
std::vector<named_value> fleet_ship_values(const held_game& game, const std::string& people,
                                           const std::string& kind);
/// The list of models (`fleet.orrow`) a people's ships are drawn from; empty: it has none.
std::string fleet_model_set(const held_game& game, const std::string& people);

// ---- ship_tool_commands.cpp --------------------------------------------------------------------

/// The answer of `ship.compare`.
nlohmann::ordered_json ships_compared(const held_game& game);

} // namespace starspeed::studio
