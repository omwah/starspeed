#pragma once
// What the commands of parts and those of items share: adding, naming, looking for and removing an
// item in every place a pack has it (part_list_commands.cpp).

#include "studio/core/command_table.h"
#include "studio/core/data_edit.h"

#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::studio {

/// What holds an item in the pack's data now, for a change of its line on the trade page and of
/// what the engine room says with it: the words it had there, to those it is to have.
core::result<void> change_line(data_edit& edit, const project& pack, const held_game& game,
                               int item, const std::string& name, const std::string& line);

/// Gives the item the name `name` in every place the studio changes, and says so. The words that
/// may still have the old name, for `tell_what_still_says` as the edit is finished.
core::result<nlohmann::ordered_json> change_name(data_edit& edit, const project& pack,
                                                 const held_game& game, int item,
                                                 const std::string& name);

/// Leaves in `still` the words that have the old name once the other places of the same words are
/// changed too, as `still_say` of an answer lists them, and says so where there are any.
void tell_what_still_says(data_edit& edit, nlohmann::ordered_json& still);

/// Whether anything else in the pack's files finds the item by its id, as a conversation that asks
/// for it does.
core::result<bool> found_by_id(const project& pack, const held_game& game, int item);

/// Why the family `name` cannot be an item's (empty: it can).
std::string family_fault(const std::string& name);

/// What the argument `sockets` of the commands that add a part is.
inline constexpr const char* sockets_help =
    "which sockets take the part: the numbers of the sockets, from 1, by the names of the bays, "
    "for example {\"drive\": [1, 3]}, or {} for none; left out, those that take the part like= "
    "names. part.show lists a part's sockets";

/// What the argument `outline` of the commands that add an item is.
inline constexpr const char* outline_help =
    "the outline of the plain picture, which stands for the item where it has none of its own: in "
    "The Long Ebb round, square, octagon or hexagon; left out, the shape of the sockets that take "
    "it, or the usual one";

/// Puts how many of the item `id` a new game's hold has; 0: none.
core::result<void> put_in_new_game(data_edit& edit, const held_game& game, const std::string& id,
                                   const nlohmann::ordered_json& count);

/// The commands `item.add`, `item.mentions` and `item.remove`: as those of parts, for any item. A
/// command's name says which of the two it is.
core::result<nlohmann::ordered_json> add_an_item(studio_session& on, const std::string& command,
                                                 const nlohmann::ordered_json& args);
core::result<nlohmann::ordered_json> item_mentions(studio_session& on, const std::string& command,
                                                   const nlohmann::ordered_json& args);
core::result<nlohmann::ordered_json> remove_an_item(studio_session& on, const std::string& command,
                                                    const nlohmann::ordered_json& args);

} // namespace starspeed::studio
