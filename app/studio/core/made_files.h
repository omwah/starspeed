#pragma once
// The files of a pack that a tool of the pack's writes, as the pack lists them in
// `tools/made_files.json`. The studio only reads such a file, since the tool would write over a
// change to it, and after a change says which tools are to be run again.

#include "core/error.h"
#include "studio/core/project.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio {

inline constexpr std::string_view made_files_path = "tools/made_files.json";

/// Where the tool that writes the trading page (`layouts/trade.json`) reads what the page has for
/// each item: the item's line of words, by its id, and, for an item without a picture of its own,
/// whose picture it has.
struct trade_page_sources {
    std::string words_file, words_at; ///< `words/screens.json` and `trade/about`
    std::string pictures_file;        ///< `tools/trade_pictures.json`: an item's id by an item's id
};

/// One tool: how it is run (from the pack's folder), what it writes and what it is made from. A
/// file is a path in the pack, whose last part may have one `*` for any letters; `#key` after it
/// is only what the file has under that key.
struct maker {
    std::string run;
    std::vector<std::string> writes, reads;
    std::optional<trade_page_sources> trade_page;
    /// The words the tool copies as they are: from where, and to where (see word_links.h).
    std::vector<std::pair<std::string, std::string>> words;
    /// Whether the tool gives the engine room (`layouts/engine_room.json`) an entry for each item
    /// of the hold as the studio does (hold_slots.h).
    bool hold_slots = false;
    /// Whether the tool has the engine room say of each empty socket what part it takes, with the
    /// part's name as `change_socket_words` puts it there (hold_slots.h).
    bool socket_words = false;
    /// Whether it gives the room a column with a name and words, and no picture, for each part it
    /// knows no picture of, as the studio does (hold_slots.h too).
    bool part_columns = false;
};

/// The tools the pack lists; none where it has no list. A list that cannot be read is an error.
core::result<std::vector<maker>> makers_of(const project& pack);

/// The places the pack keeps the same words at twice, by hand, as pairs (see word_links.h).
core::result<std::vector<std::pair<std::string, std::string>>> same_words_of(const project& pack);

/// The room a pack says some of its words have, where the studio does not know it by itself: the
/// words' place as a pair of `same_words_of` names one, the font by its name and its number among
/// the fonts of that name, how wide a line is in the units of the page, and how many there are.
struct word_room {
    std::string words, font;
    int size = 0, width = 0, lines = 1;
};
core::result<std::vector<word_room>> word_rooms_of(const project& pack);

/// The file and the place in it that `one`, a path with `#place` after it, names.
std::pair<std::string_view, std::string_view> parts_of_place(std::string_view one);

/// Whether `path` is one that `pattern` names: a path whose parts may each have one `*`, for any
/// letters but `/`.
bool names_path(std::string_view pattern, std::string_view path);

/// Why the change of the file `path` from `before` to `after` may not be made: a tool writes what
/// it changes. Nothing where it may, as with the items' entries of a trading page whose tool says
/// where it reads them, and with words the tool copies: they are changed there too.
std::optional<std::string> written_by_a_tool(const std::vector<maker>& makers,
                                             const std::string& path, std::string_view before,
                                             std::string_view after);

/// How the tool is run that writes the file `path`, or what the file has under its key `key`;
/// empty where none does.
std::string tool_that_writes(const std::vector<maker>& makers, std::string_view path,
                             std::string_view key);

} // namespace starspeed::studio
