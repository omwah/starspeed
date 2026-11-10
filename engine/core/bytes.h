#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace starspeed::core {

using byte_view = std::span<const std::uint8_t>;
using byte_vector = std::vector<std::uint8_t>;

/// Reads little-endian values from a byte range with bounds checking.
///
/// Reading past the end never touches memory outside the range: the read
/// returns 0 and the reader is marked failed. Parsers can therefore read a
/// whole structure straight through and check `ok()` once at the end, instead
/// of testing every field.
class byte_reader {
public:
    explicit byte_reader(byte_view data) noexcept : data_(data) {}

    bool ok() const noexcept { return ok_; }
    std::size_t pos() const noexcept { return pos_; }
    std::size_t size() const noexcept { return data_.size(); }
    std::size_t remaining() const noexcept { return data_.size() - pos_; }
    bool at_end() const noexcept { return pos_ >= data_.size(); }

    /// Moves to an absolute position. Seeking past the end fails the reader.
    void seek(std::size_t p) noexcept {
        if (p > data_.size())
            fail();
        else
            pos_ = p;
    }
    void skip(std::size_t n) noexcept {
        if (n > remaining())
            fail();
        else
            pos_ += n;
    }
    /// Skips to the next even position (the formats pad blocks to words).
    void align2() noexcept { skip(pos_ & 1); }

    std::uint8_t u8() noexcept {
        if (remaining() < 1)
            return fail();
        return data_[pos_++];
    }
    std::uint16_t u16() noexcept {
        if (remaining() < 2)
            return fail();
        const auto v = static_cast<std::uint16_t>(data_[pos_] | data_[pos_ + 1] << 8);
        pos_ += 2;
        return v;
    }
    std::uint32_t u32() noexcept {
        const std::uint32_t lo = u16();
        return lo | static_cast<std::uint32_t>(u16()) << 16;
    }
    /// The next `n` bytes (empty and failed if fewer remain).
    byte_view bytes(std::size_t n) noexcept {
        if (remaining() < n) {
            fail();
            return {};
        }
        auto v = data_.subspan(pos_, n);
        pos_ += n;
        return v;
    }
    /// A fixed-size text field, cut at the first NUL.
    std::string_view text(std::size_t n) noexcept {
        auto b = bytes(n);
        std::string_view s(reinterpret_cast<const char*>(b.data()), b.size());
        return s.substr(0, s.find('\0'));
    }

private:
    std::uint8_t fail() noexcept {
        ok_ = false;
        return 0;
    }

    byte_view data_;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

/// Reads a little-endian u16 at `at`, or 0 if out of range (for table peeks).
inline std::uint16_t peek_u16(byte_view d, std::size_t at) noexcept {
    return at + 2 <= d.size() ? static_cast<std::uint16_t>(d[at] | d[at + 1] << 8) : 0;
}

} // namespace starspeed::core
