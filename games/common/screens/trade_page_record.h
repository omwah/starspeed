#pragma once
// A trading page's layout record and words from a pack's `layouts/trade.json`.

#include "core/error.h"
#include "games/common/screens/trade_page.h"

#include <string>
#include <string_view>

namespace starspeed::games::screens {

/// Where a pack keeps its trading page's record.
inline constexpr const char* trade_page_record_file = "layouts/trade.json";

/// Reads a trading page's record: its layout (which names its pictures and fonts) and its words.
/// A key it does not know, a value of the wrong kind or out of range, or a list of the wrong
/// length is refused, naming `file` and the place in it. The pictures, palette and fonts of the
/// result are left for whoever loads them. `items` is how many items the game has (the original
/// games' 23 unless it gives a list of its own): the record gives a picture and a name for each.
core::result<trade_page::assets>
read_trade_page_record(std::string_view text, const std::string& file,
                       std::size_t items = trade::item_table::original()->size());

/// What is wrong with a page's record for a game's list of items (empty: nothing): an item whose
/// family no table of the page is named for, goods in the components table or parts in the
/// resources table, or carried goods where the page has one table only.
std::string trade_page_items_problem(const trade_page_layout& layout,
                                     const trade::item_table& items);

} // namespace starspeed::games::screens
