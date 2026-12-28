#pragma once
// Which sockets of the ship take a part, in the pack's `rules/ship.json`: for the commands that add
// a part, change its sockets and remove it. An entry of a bay's list may stand for several sockets
// alike (`repeat`); one that comes to stand for sockets that differ is split, and is put together
// again when they are alike.

#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"

#include <cstddef>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

namespace starspeed::studio {

/// What the player calls a bay: its name in the engine room of the pack; else the ship's file's.
std::string bay_words(const held_game& game, std::size_t bay);

/// The bay that the ship's file or the player calls `name`; an error that names those there are.
core::result<std::size_t> bay_called(const held_game& game, const std::string& name);

/// The sockets of each bay, from 0.
using socket_choice = std::vector<std::set<std::size_t>>;

/// The sockets that take the part `item` (-1: none does).
socket_choice sockets_that_take(const held_game& game, int item);

/// The sockets that `numbers`, a list of numbers from 1, names of the bay. `by_bay`: the command
/// was given such lists by the bays' names, for the example of a refusal.
core::result<std::set<std::size_t>> sockets_named(const held_game& game, std::size_t bay,
                                                  const nlohmann::ordered_json& numbers,
                                                  bool by_bay = false);
/// Those that `value`, such lists by the bays' names, names of the whole ship.
core::result<socket_choice> sockets_chosen(const held_game& game,
                                           const nlohmann::ordered_json& value);

/// The sockets in words: "DRIVE 1, 3, LANCE 2" (empty: none).
std::string sockets_in_words(const held_game& game, const socket_choice& chosen);

/// Has the sockets `wanted` of the bay take the part `id`, and no other of the bay.
core::result<void> take_in_sockets(data_edit& edit, std::size_t bay, const std::string& id,
                                   const std::set<std::size_t>& wanted);

/// Has the bays' lists be written as they were before a change they are again the same as: after a
/// part was taken out of them, a person's own entries and spelling come back.
void sockets_as_before(data_edit& edit);

/// Puts together the entries of the bay's list that `take_in_sockets` had split, where they were
/// not alike in `before`, the list as it was, and are now.
core::result<void> join_sockets(data_edit& edit, std::size_t bay,
                                const nlohmann::ordered_json& before);

} // namespace starspeed::studio
