#pragma once

#include "core/bytes.h"

#include <array>
#include <cstdint>

namespace starspeed::games::flight {

/// The fixed-point arithmetic ships fly with. Angles are 16-bit fractions of a turn (65536 is a full
/// circle); sines and cosines are Q15 (32767 is 1.0). It uses its own sine table, a quarter of
/// which the game ships in its program file, interpolated on the low byte of the angle.
class flight_math {
public:
    static constexpr std::size_t table_entries = 257;
    static constexpr std::size_t table_bytes = table_entries * 2;

    /// `table` holds 257 little-endian words: the sine at every 1/256 of a turn, then the first
    /// entry again.
    explicit flight_math(core::byte_view table);

    std::int16_t sin(std::uint16_t angle) const;
    std::int16_t cos(std::uint16_t angle) const { return sin(static_cast<std::uint16_t>(angle + 0x4000)); }

    /// `a * b / 32768`, rounded.
    static std::int16_t mul(std::int16_t a, std::int16_t b);

    /// The angle in -0x4000..0x4000 whose sine is `v` (the inverse of `sin`, found by searching the
    /// table and interpolating).
    std::int16_t arcsin(std::int16_t v) const;

    /// |a| / |b| as a Q15 ratio carrying the product of the signs of `a` and `b`.
    static std::int16_t signed_ratio(std::int16_t a, std::int16_t b);

    /// `arcsin` seen from the other side of the quarter turn: 0x4000 - arcsin(v).
    std::int16_t arccos(std::int16_t v) const;

private:
    std::array<std::int16_t, table_entries> table_{};
};

} // namespace starspeed::games::flight
