#pragma once
// What a new game's ship carries, in JSON.

#include "core/error.h"
#include "games/common/trade/trade.h"

#include <memory>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The most of one item a ship may start with: a reader's bound.
constexpr int starting_goods_most = 100000;

/// Reads what a new game's ship carries from `text` (the file named `where`):
///
///     {"keel_weld": 2, "ballast_ice": 5}
///
/// each key the id of a fitted or carried item of `items`, each value a whole number from 0 to
/// `starting_goods_most` (an item that is left out is none). The tank's contents are not goods: an
/// item that is not on the list, or the tank's, a value of the wrong kind or out of range is
/// refused, naming `where` and the place.
core::result<trade::holdings>
read_starting_goods_json(std::string_view text, const std::string& where,
                         std::shared_ptr<const trade::item_table> items);

} // namespace starspeed::games::supply
