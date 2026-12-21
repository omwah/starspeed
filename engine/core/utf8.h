#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace starspeed::core {

/// Whether `text` is UTF-8: each character whole, in its shortest form, no surrogate, at most
/// U+10FFFF (what a saved game, which is JSON, can hold).
inline bool utf8_text(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        const std::size_t length = c < 0x80           ? 1
                                   : (c >> 5) == 0x6  ? 2
                                   : (c >> 4) == 0xE  ? 3
                                   : (c >> 3) == 0x1E ? 4
                                                      : 0;
        if (length == 0 || i + length > text.size())
            return false;
        std::uint32_t code = length == 1 ? c : c & (0xFFu >> (length + 1));
        for (std::size_t k = 1; k < length; ++k) {
            const auto next = static_cast<unsigned char>(text[i + k]);
            if ((next & 0xC0) != 0x80)
                return false;
            code = (code << 6) | (next & 0x3F);
        }
        constexpr std::uint32_t least[] = {0, 0, 0x80, 0x800, 0x10000};
        if (length > 1 &&
            (code < least[length] || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)))
            return false;
        i += length;
    }
    return true;
}

/// Whether `text` is at most `most` letters (of UTF-8: the bytes that begin a character) and at
/// most four bytes a letter of them (`4 * most` bytes all told), as UTF-8 never takes more.
inline bool letters_within(std::string_view text, int most) {
    // (Bytes that begin no letter are counted too, four to a letter: no text of a few letters
    // holds megabytes.)
    if (most < 0 || text.size() > 4 * static_cast<std::size_t>(most))
        return false;
    long long count = 0;
    for (const char c : text)
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80)
            ++count;
    return count <= most;
}

} // namespace starspeed::core
