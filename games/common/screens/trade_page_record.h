#pragma once
// A trading page's layout record and words from a pack's `layouts/trade.json`.

#include "core/error.h"
#include "games/common/screens/trade_extras.h"
#include "games/common/screens/trade_page.h"
#include "games/common/ui/colour_places.h"

#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// Where a pack keeps its trading page's record.
inline constexpr const char* trade_page_record_file = "layouts/trade.json";

/// Reads a trading page's record: its layout (which names its pictures and fonts) and its words.
/// A key it does not know, a value of the wrong kind or out of range, or a list of the wrong
/// length is refused, naming `file` and the place in it. The pictures, palette and fonts of the
/// result are left for whoever loads them. `items` is how many items the game has (the original
/// games' 23 unless it gives a list of its own): the record gives a picture and a name for each.
/// `names` are the colours the pack names (null: any name is taken for one, unseen).
core::result<trade_page::assets>
read_trade_page_record(std::string_view text, const std::string& file,
                       std::size_t items = trade::item_table::original()->size(),
                       const ui::colour_names* names = nullptr);

/// Where a pack keeps the buttons the default trading page has besides the deal and the clear.
inline constexpr const char* trade_buttons_file = "layouts/trade_buttons.json";

/// Reads the buttons a pack adds to the default trading page: `{"extra_buttons": [{"label", "target"}]}`
/// (at most `most_default_extra_buttons`; the page puts them in a row itself, so there is no `place`).
/// Refusals name `file` and the place in it, as `read_trade_page_record` does.
core::result<std::vector<trade_extra_button>> read_trade_buttons_record(std::string_view text,
                                                                        const std::string& file);

/// What is wrong with the lists of a record that need an entry for each item: `counts` has each of
/// `items.pictures`, `words.items` and `words.about` (if given) whose length is not `items` (or that
/// is not a list), as `items.pictures has 23`; `indexes` has each picture that is not one of the
/// cuts, as `items.pictures[3]: is 5, and items.cuts has only 2 cuts (...)`.
struct trade_page_list_problems {
    std::vector<std::string> counts;
    std::vector<std::string> indexes;
};
trade_page_list_problems trade_page_list_lengths(const nlohmann::json& record, std::size_t items);

/// What is wrong with a page's record for a game's list of items (empty: nothing): an item whose
/// family no table of the page is named for, goods in the components table or parts in the
/// resources table, or carried goods where the page has one table only. Every such item is told,
/// separated by "; ".
std::string trade_page_items_problem(const trade_page_layout& layout,
                                     const trade::item_table& items);

/// Gives each item that has the plain picture the one of the outline the item names, where the
/// record has outlines. Returns why it cannot (empty: it has): an item names an outline that is not
/// one of them.
std::string take_trade_outlines(trade_page_layout& layout, const trade::item_table& items);

} // namespace starspeed::games::screens
