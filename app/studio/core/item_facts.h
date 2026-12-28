#pragma once
// What the commands of items tell: every place a pack has an item in, and what is still to be done
// before a player meets it whole. An item is an entry of `rules/items.json`.

#include "studio/core/held_game.h"
#include "studio/core/socket_edit.h"

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

/// Why the items of a game are not the pack's to change (empty: they are).
std::string no_items_of_its_own(const held_game& game);

/// The kind of an item as `rules/items.json` writes it: `fitted`, `carried` or `tank`.
const char* kind_name(const held_game& game, int item);

/// The line the trade page says of the item (empty: none).
std::string trade_line(const held_game& game, int item);

/// The item whose picture the trade page shows for this one, or `plain_picture` where it shows the
/// plain one (none: the item has its own, or the pack lays out no trade page).
core::result<std::optional<int>> picture_lent_by(const project& pack, const held_game& game,
                                                 int item);

/// Says how the engine room shows a part that these sockets take, where it has no plain picture.
std::string no_plain_part(const held_game& game, const socket_choice& sockets);

/// How many of the item a new game's hold has.
int in_new_game(const held_game& game, int item);

/// What is still to be done for the item, a sentence or two for each thing.
core::result<std::vector<std::string>> left_to_do(const project& pack, const held_game& game,
                                                  int item);

/// The answers of `item.list` and `item.show`.
core::result<nlohmann::ordered_json> items_listed(const project& pack, const held_game& game);
core::result<nlohmann::ordered_json> item_shown(const project& pack, const held_game& game,
                                                int item);

} // namespace starspeed::studio
