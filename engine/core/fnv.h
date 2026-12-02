#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace starspeed::core {

/// A 64-bit FNV-1a hash, for telling whether two runs reached the same state (not for secrecy).
/// Bytes are added in order; the same bytes give the same hash on every machine.
class fnv1a {
public:
    /// Adds `n` bytes.
    void add(const void* data, std::size_t n) {
        const auto* p = static_cast<const std::uint8_t*>(data);
        for (std::size_t i = 0; i < n; ++i)
            value_ = (value_ ^ p[i]) * 0x100000001b3ull;
    }
    /// Adds a text and a byte after it (so that "ab","c" and "a","bc" differ).
    void add(std::string_view text) {
        add(text.data(), text.size());
        add_byte(0);
    }
    void add_byte(std::uint8_t b) { add(&b, 1); }
    /// Adds a number as eight bytes, least significant first.
    void add_number(std::uint64_t n) {
        for (int i = 0; i < 8; ++i)
            add_byte(static_cast<std::uint8_t>(n >> (8 * i)));
    }
    std::uint64_t value() const { return value_; }

private:
    std::uint64_t value_ = 0xcbf29ce484222325ull;
};

/// A hash as sixteen hexadecimal digits.
inline std::string hash_text(std::uint64_t value) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i, value >>= 4)
        out[static_cast<std::size_t>(i)] = digits[value & 15];
    return out;
}

} // namespace starspeed::core
