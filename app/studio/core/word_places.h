#pragma once
// Where a pack has words that the player reads: the files, the places in them, and in plain words
// where the game shows each. Names that only files and scripts use are none of them.

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

/// How the studio knows the room words have where they are shown.
enum class shown_in {
    unknown,     ///< it does not
    message_bar, ///< the line under the cockpit's view
    system_line, ///< the line of a system's page that says what mining did
    system_menu, ///< a line of the menu there
    people_menu, ///< likewise, with a people's name after it
    description, ///< what that page says of the system
    trade_line,  ///< the trading page's line about an item
    menu_line,   ///< a line of a page of menus
    menu_words,  ///< other words of such a page
    talk,        ///< what a conversation's speaker says
};

/// One kind of words: `file` and `place` are patterns, as word_links.h has them.
struct word_place {
    std::string_view file, place;
    /// Where the game shows them. `{0}`, `{1}` stand for what the place's `*` are, `{file}` for the
    /// file's name without its folder and ending.
    std::string_view shows;
    shown_in in = shown_in::unknown;
};

/// The words of a pack's file, in the order of the file; of a data file of the pack's own, with
/// its schema where it has one, which says what each is.
struct placed_words {
    std::string at, words, shows;
    shown_in in = shown_in::unknown;
    bool known = false; ///< `shows` is of this place, and not only of the file
};
std::vector<placed_words> words_in(std::string_view path, const nlohmann::ordered_json& doc,
                                   const nlohmann::ordered_json* schema = nullptr);

/// Whether the file may have words that the player reads.
bool has_word_places(std::string_view path);

/// Whether `doc` is the words of a conversation: labels and nodes.
bool is_talk_words(std::string_view path, const nlohmann::ordered_json& doc);

/// Whether the change of a JSON file from `before` to `after` is only of words it has for the
/// player, each still one text.
bool only_words_differ(std::string_view path, std::string_view before, std::string_view after);

} // namespace starspeed::studio
