#pragma once
// The outlines the plain picture of a pack comes in: what stands for an item without a picture of
// its own is drawn round, square and so on, and an item says which in `rules/items.json`
// (`outline`). The pictures of each are named in the engine room's layout (`unpictured.outlines`)
// and in the trading page's (`items.outlines`).

#include "core/error.h"
#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"
#include "studio/core/socket_edit.h"

#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

struct plain_outline {
    std::string name;
    std::optional<int> cut; ///< which of the trading page's pictures it is there
    std::vector<int> bays;  ///< the bays whose sockets have its shape
};
struct plain_outlines {
    std::vector<plain_outline> all; ///< in the pack's order (empty: the pack has none)
    std::string usual;              ///< the one of an item that names none (empty: not known)
};
plain_outlines plain_outlines_of(const held_game& game);

/// The outline a part for these sockets is given first: the one with the shape of the most of
/// them, or the usual one.
std::string outline_for(const plain_outlines& outlines, const socket_choice& sockets);
/// The outline the item has.
std::string outline_of(const plain_outlines& outlines, const held_game& game, int item);

/// The outline called `name`; an error that names those there are.
core::result<std::string> outline_called(const plain_outlines& outlines, const std::string& name);

/// Gives the item number `item` the outline.
core::result<void> write_outline(data_edit& edit, const plain_outlines& outlines, int item,
                                 const std::string& name);

/// Whether the trading page or the engine room shows the item by the plain picture.
core::result<bool> shown_plain(const project& pack, const held_game& game, int item);

} // namespace starspeed::studio
