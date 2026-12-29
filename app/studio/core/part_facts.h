#pragma once
// What the commands of ship parts tell: a part is an item of `rules/items.json` that a ship fits.
// What a part gives is measured, by the game's own rules, on a new game's ship with none of it
// fitted, one, two and so on.

#include "studio/core/ship_facts.h"

#include <string>
#include <vector>

namespace starspeed::studio {

inline constexpr const char* items_file = "rules/items.json";
inline constexpr const char* ship_rules_file = "rules/ship.json";
inline constexpr const char* starting_goods_file = "content/starting_goods.json";

/// The numbers of the game's items that a ship fits, in the file's order.
std::vector<int> parts_of(const held_game& game);

/// The part files or the player call `name` (capital letters do not count); an error that names
/// those there are.
core::result<int> part_called(const held_game& game, const std::string& name);

/// The id and the shown name of an item.
const std::string& part_id(const held_game& game, int item);
std::string part_name(const held_game& game, int item);

/// How many sockets take the part, and how many of them a new game's ship has it in.
int sockets_taking(const held_game& game, int item);
int fitted_in_new_ship(const held_game& game, int item);

/// A socket that an encounter fits the player's ship's part in, from 0.
struct encounter_fit {
    std::string encounter, bay;
    std::size_t socket = 0;
};
/// Where the pack's encounters fit the player's ship with the part `id`, encounter by encounter.
std::vector<encounter_fit> encounters_fitting(const held_game& game, const std::string& id);

/// Every value `part.set` changes of the part, in the order they are shown.
std::vector<grouped_value> part_values(const held_game& game, int item);

/// One of the five things that parts above a count add to, as `above_count` of the ship's file
/// names it.
struct extra_role {
    const char* name;
    std::string words; ///< for a sentence: "the main gun's rate of fire"
};
const std::vector<extra_role>& extra_roles();

/// A line that tells the player of a part: where the pack has it, and the words.
struct part_words {
    std::string file, at, words;
};
/// What the engine room and the trading page say of the part.
std::vector<part_words> words_about(const held_game& game, int item);

/// The answers of `part.list` and `part.show`; refused where the ship is the original games'.
core::result<nlohmann::ordered_json> parts_listed(const held_game& game);
core::result<nlohmann::ordered_json> part_shown(const held_game& game, int item);

/// Why the parts of a game without a ship of its own cannot be changed; empty where they can.
std::string no_parts_of_its_own(const held_game& game);

} // namespace starspeed::studio
