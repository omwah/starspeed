#pragma once
// The lines of a trading page's list that holds the items of every family of the game's list, each
// family under a heading, and the cursor's walk over them: the default page's, and a pack's own
// layout's when it asks for one page (`"one_page"`).

#include "games/common/trade/item_table.h"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// One line of such a list: the heading of a family (`item` -1, the words in `words`) or an item
/// (`item` its number).
struct trade_line {
    int item = -1;
    std::string words;
};

/// A family's name as the heading over its items: in capitals, with the underscores spaces.
std::string trade_heading_words(const std::string& family);

/// The lines of a list in the order of the game's families, each family's heading before its items
/// (in the list's order); `listed` says which items the list holds, and a family with none has no
/// heading. With `first`, the items of a family it is true of come before those it is not true of.
std::vector<trade_line> trade_lines(const trade::item_table& items,
                                    const std::function<bool(int)>& listed,
                                    const std::function<bool(int)>& first = {});

/// Whether the line at `at` is an item (not a heading, nor past the end).
bool is_item_line(const std::vector<trade_line>& lines, std::size_t at);
/// Whether any line is an item.
bool has_item_line(const std::vector<trade_line>& lines);
/// The item line nearest after (`by` 1) or before (`by` -1) `at`; `at` where there is none.
std::size_t next_item_line(const std::vector<trade_line>& lines, std::size_t at, int by);
/// Puts a cursor on an item line: where it is, or the next one after it, or the last one before it.
void settle_line_cursor(const std::vector<trade_line>& lines, std::size_t& cursor);
/// Scrolls a list's first line so that its cursor is among the `rows` shown, with the heading of
/// the family the cursor is the first item of shown above it (where the page has room for both).
void keep_line_in_view(std::size_t& first, std::size_t cursor, int rows,
                       const std::vector<trade_line>& lines);

} // namespace starspeed::games::screens
