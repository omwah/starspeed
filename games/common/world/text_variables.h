#pragma once
// The game's variables that hold text: what a variable's text may be, and how one is set so that a
// name holds a number or a text, never both.

#include "core/utf8.h"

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
        return "a variable's text is at most " + std::to_string(text_ceilings::letters) +
               " letters and " + std::to_string(text_ceilings::bytes) +
               " bytes (a technical ceiling)";
    if (!core::utf8_text(text))
        return "a variable's text must be UTF-8";
    return {};
}

/// Why the texts `texts` holds, with `name` holding `text` in place of what it holds now, would be
/// past the ceilings of how many there are and their bytes together; or empty.
inline std::string texts_fault(const text_map& texts, const std::string& name,
                               std::string_view text) {
    std::size_t count = 0, bytes = text.size();
    for (const auto& [held, value] : texts)
        if (held != name)
            ++count, bytes += value.size();
    if (count + 1 > text_ceilings::count)
        return "the game holds " + std::to_string(text_ceilings::count) +
               " variables of text at the most (a technical ceiling)";
    if (bytes > text_ceilings::all_bytes)
        return "the game's variables of text come to " +
               std::to_string(text_ceilings::all_bytes >> 20) +
               " MiB at the most, all together (a technical ceiling)";
    return {};
}

/// Sets `name` to the text `text`: the name holds no number after. @return why it is refused
/// (nothing then changes), or empty.
inline std::string set_text(std::map<std::string, std::int64_t>& numbers, text_map& texts,
                            const std::string& name, std::string text) {
    if (auto why = text_fault(text); !why.empty())
        return why;
    if (auto why = texts_fault(texts, name, text); !why.empty())
        return why;
    numbers.erase(name);
    texts[name] = std::move(text);
    return {};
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
