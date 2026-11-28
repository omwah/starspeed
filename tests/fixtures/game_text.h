#pragma once
// Checks that a line holds some words of a game without writing them here: the words are given by their
// length and the FNV-1a hash of their bytes.
#include <cstdint>
#include <string_view>

namespace starspeed::testing {

struct game_words {
    std::size_t length;
    std::uint64_t hash;
};

inline constexpr std::uint64_t words_hash(std::string_view text) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (const char c : text)
        h = (h ^ static_cast<unsigned char>(c)) * 0x100000001B3ull;
    return h;
}

/// Whether `text` is exactly these words.
inline bool is_words(std::string_view text, game_words w) { return text.size() == w.length && words_hash(text) == w.hash; }

/// Whether these words stand anywhere in `text`.
inline bool has_words(std::string_view text, game_words w) {
    for (std::size_t at = 0; at + w.length <= text.size(); ++at)
        if (is_words(text.substr(at, w.length), w))
            return true;
    return false;
}

} // namespace starspeed::testing
