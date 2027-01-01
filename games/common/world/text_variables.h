#pragma once
// The game's variables that hold text: what a variable's text may be, and how one is set so that a
// name holds a number or a text, never both.

#include "core/utf8.h"
#include "core/words.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace starspeed::games {

/// The game's variables that hold text, by name (beside the whole numbers of the same world).
using text_map = std::map<std::string, std::string>;

/// The technical ceilings of the variables that hold text: kept so that a damaged saved game or a
/// script cannot run the program out of memory.
namespace text_ceilings {
constexpr int letters = 4000;               ///< letters (of UTF-8) of one variable's text
constexpr std::size_t bytes = 4 * letters;  ///< bytes of one variable's text (four a letter)
constexpr std::size_t count = 4096;         ///< variables that hold text at once
constexpr std::size_t all_bytes = 1u << 20; ///< bytes of all their texts together
} // namespace text_ceilings

/// Why `text` cannot be a variable's text, or empty: it is UTF-8 of at most 4000 letters and 16000
/// bytes (an empty text is a text).
inline std::string text_fault(std::string_view text) {
    if (!core::letters_within(text, text_ceilings::letters))
        return core::tr(
            "text_variables.variables_text_most_letters_bytes",
            {std::to_string(text_ceilings::letters), std::to_string(text_ceilings::bytes)});
    if (!core::utf8_text(text))
        return core::tr("text_variables.variables_text_must_utf_8");
    return {};
}

/// The variables that tell who a talk is with, both texts, held while it lasts: the id of the
/// object of the room that it is with (empty where no room shows it), and the name of that one.
inline constexpr const char* talk_with_variable = "talk.with";
inline constexpr const char* talk_with_name_variable = "talk.with.name";

/// Whether `name` is one of the variables the program keeps as a whole number: what it fills in,
/// counts, saves in an original's form or a conversation's actions write. None of them can hold
/// text (so that code of the program's that writes or reads one as a number never meets a text).
inline bool program_number(std::string_view name) {
    static constexpr std::string_view prefixes[] = {
        "species.", "system.",        "systems.", "room.", "score.", "chart.",
        "status.",  "trade.",         "talk.",    "ship.", "saved.", "hs_spare.",
        "rand.",    "species_color.", "drive.",   "goal.",
    };
    static constexpr std::string_view names[] = {
        "panels_broken", "panels_mended", "named_species", "carries_item",
        "escape_cost",   "event_counter", "hostile",
    };
    if (name == talk_with_variable || name == talk_with_name_variable)
        return false;
    for (const auto prefix : prefixes)
        if (name.starts_with(prefix))
            return true;
    for (const auto whole : names)
        if (name == whole)
            return true;
    return false;
}

/// The bytes a text variable counts for toward the ceiling of all of them together: its name's and
/// its text's.
inline std::size_t text_bytes(std::string_view name, std::string_view text) {
    return name.size() + text.size();
}

/// Why the texts `texts` holds, with `name` holding `text` in place of what it holds now, would be
/// past the ceilings of how many there are and their bytes (names and texts) together; or empty.
/// A text hidden by a number of its name (see `text_of`) is not counted.
inline std::string texts_fault(const std::map<std::string, std::int64_t>& numbers,
                               const text_map& texts, const std::string& name,
                               std::string_view text) {
    std::size_t count = 0, bytes = text_bytes(name, text);
    for (const auto& [held, value] : texts)
        if (held != name && !numbers.contains(held))
            ++count, bytes += text_bytes(held, value);
    if (count + 1 > text_ceilings::count)
        return core::tr("text_variables.game_holds_variables_text_most",
                        {std::to_string(text_ceilings::count)});
    if (bytes > text_ceilings::all_bytes)
        return core::tr("text_variables.games_variables_text_come_mib",
                        {std::to_string(text_ceilings::all_bytes >> 20)});
    return {};
}

/// Sets `name` to the text `text`: the name holds no number after. @return why it is refused
/// (nothing then changes), or empty.
inline std::string set_text(std::map<std::string, std::int64_t>& numbers, text_map& texts,
                            const std::string& name, std::string text) {
    if (program_number(name))
        return core::tr("text_variables.variable_program_keeps_whole_number", {name.substr(0, 64)});
    if (auto why = text_fault(text); !why.empty())
        return why;
    if (auto why = texts_fault(numbers, texts, name, text); !why.empty())
        return why;
    numbers.erase(name);
    texts[name] = std::move(text);
    return {};
}

/// Drops every text a number of its name hides (one that code writing numbers alone has put a
/// number beside), so that the name holds the number alone, as it is read: what keeps a name from
/// holding both, run wherever the texts are looked at or written.
inline void settle_texts(const std::map<std::string, std::int64_t>& numbers, text_map& texts) {
    std::erase_if(texts, [&](const auto& held) { return numbers.contains(held.first); });
}

/// Sets `name` to the number `value`: the name holds no text after.
inline void set_number(std::map<std::string, std::int64_t>& numbers, text_map& texts,
                       const std::string& name, std::int64_t value) {
    texts.erase(name);
    numbers[name] = value;
}

/// The text `name` holds, or null where it holds none (it holds a number, or nothing). A name
/// that holds a number is a number, whatever text was left beside it by code that wrote the number
/// alone: the number is what is read.
inline const std::string* text_of(const std::map<std::string, std::int64_t>& numbers,
                                  const text_map& texts, const std::string& name) {
    if (numbers.contains(name))
        return nullptr;
    const auto it = texts.find(name);
    return it == texts.end() ? nullptr : &it->second;
}

} // namespace starspeed::games
