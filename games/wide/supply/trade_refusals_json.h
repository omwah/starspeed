#pragma once
// What a species will not trade while the table holds something else, in JSON.

#include "core/error.h"
#include "games/common/trade/item_table.h"
#include "games/common/trade/trade.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::supply {

/// Where a pack keeps the rows.
inline constexpr const char* trade_refusals_file = "rules/trade_refusals.json";
/// The most rows a file may give, and the most characters of a row's message.
inline constexpr std::size_t most_trade_refusals = 64;
inline constexpr std::size_t longest_refusal_message = 80;

/// Reads the refusals of the trading table from `text` (the file named `where`):
///
///     {"refusals": [{"offered": ["ore"], "refused": ["hull"], "message": "NOT FOR ORE"}]}
///
/// each id one of `items`, each list with at least one and none twice, `message` 1 to
/// `longest_refusal_message` characters on one line. The tank's contents cannot be offered. A key
/// it does not know, a value of the wrong kind or out of range is refused, naming `where` and the
/// place.
core::result<std::vector<trade::refusal_row>>
read_trade_refusals_json(std::string_view text, const std::string& where,
                         const trade::item_table& items);

} // namespace starspeed::games::supply
