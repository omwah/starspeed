#pragma once
// The entries a pack's trading page (`layouts/trade.json`) has for each item of the game: which of
// the page's pictures it has, its name and a line of words. Adding or removing an item changes
// them, and nothing else of the page. Where a tool of the pack's writes the page, the tool's entry
// in `tools/made_files.json` says where it reads the words and the pictures (`trade_page`), and the
// studio changes them there too, so that the page the tool writes is the one the studio wrote.

#include "core/error.h"
#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"
#include "studio/core/made_files.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

inline constexpr const char* trade_page_file = "layouts/trade.json";

/// The trading page of a pack, as a part added to it or taken out of it finds it.
struct trade_page {
    bool there = false;       ///< the pack lays its trading page out
    bool has_lines = false;   ///< it has a line of words for each item
    std::string why_not;      ///< why its items' entries cannot be changed (empty: they can)
    std::string tool;         ///< how the tool that writes it is run (empty: none does)
    trade_page_sources reads; ///< where that tool reads the words and the pictures
    /// Which of its pictures is the plain one, that an item without a picture has (`unpictured`).
    std::optional<int> plain;
};
/// In place of the item whose picture another gets: the page's plain picture.
inline constexpr int plain_picture = -1;
core::result<trade_page> trade_page_of(const project& pack, const held_game& game);

/// Whether the trading page `after` is `before` but for its items' entries.
bool only_items_differ(std::string_view before, std::string_view after);

/// Whether `file` is one a tool reads the page's entries from, and the change to it is of those
/// entries only (each a text by an item's id). Nothing where the file is none of them; else why
/// the change may not be made, or an empty text where it may.
std::optional<std::string> trade_source_fault(const std::vector<maker>& makers,
                                              const std::string& file, std::string_view before,
                                              std::string_view after);

/// The room the pack's trading page has for a line about an item or for its name; none where the
/// pack has no page of its own.
struct line_room {
    std::string font;
    int size = 0, width = 0;
};
std::optional<line_room> trade_line_room(const held_game& game);

/// The item files or the player call `name` (capital letters do not count); an error that names
/// those there are.
core::result<int> item_called(const held_game& game, const std::string& name);

/// Why `words` cannot be an item's line on the page (nothing: they can): they must be one line,
/// of letters the page's font has, no wider than the place the page has for them.
std::optional<std::string> line_fault(const held_game& game, const std::string& words);

/// Why the page cannot show `name` as an item's (nothing: it can): it has one line for it.
std::optional<std::string> name_width_fault(const held_game& game, const std::string& name);

/// Gives the item's entries the new name `now`, its line too where that starts with the name `was`
/// and a colon.
core::result<void> rename_on_trade_page(data_edit& edit, const trade_page& page,
                                        const held_game& game, int item, const std::string& was,
                                        const std::string& now);

/// Gives the item the line `line`, there and where the tool that writes the page reads it.
core::result<void> write_on_trade_page(data_edit& edit, const trade_page& page,
                                       const held_game& game, int item, const std::string& line);
/// Gives the item the picture that the page shows for the item `picture`, or the plain one,
/// likewise.
core::result<void> lend_on_trade_page(data_edit& edit, const trade_page& page,
                                      const held_game& game, int item, int picture);

/// Adds the entries of a new item, the last one, with the picture of the item `picture`, or the
/// plain one.
core::result<void> add_to_trade_page(data_edit& edit, const trade_page& page, const held_game& game,
                                     const std::string& id, const std::string& name,
                                     const std::string& words, int picture);
/// Takes the entries of the item out.
core::result<void> remove_from_trade_page(data_edit& edit, const trade_page& page,
                                          const held_game& game, int item);

} // namespace starspeed::studio
