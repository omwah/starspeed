#pragma once
// Changes of the prices of one item, for the commands of prices and those of items.

#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"

#include <map>
#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::studio {

/// Puts `prices` (by `sells` and `buys`; 0 is not traded) in the row at `row` of `file`, which
/// lists the prices by the items' order or by their ids. `make_row`: a row not there is made.
core::result<void> put_prices(data_edit& edit, const std::string& file, const std::string& row,
                              int item, const std::string& id,
                              const std::map<std::string, int>& prices, bool make_row);

/// Sets what peoples charge and pay for the item, as `{"vellid": {"sells": 3, "buys": null}}`.
core::result<void> set_peoples_prices(data_edit& edit, const held_game& game, int item,
                                      const std::string& id, const nlohmann::ordered_json& peoples);

} // namespace starspeed::studio
