#pragma once

#include "core/bytes.h"

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::games::space3d {

/// The game's table-driven trigonometry and distance arithmetic.
///
/// Angles are 16-bit fractions of a turn (65536 = 360 degrees). Sines and cosines are Q15: 32767
/// stands for 1.0. The results are exactly the original's, including its table lookups and
/// roundings, because flight, targeting and drawing all depend on the same values.
class trig {
public:
    /// `tables` is the 0x3C00-byte block the game ships in its executable (quarter-wave sine at 0,
    /// arctangent at 0x1000, length ratios at 0x3000 and 0x3200); `octants` is its 16-entry
    /// octant base table.
    trig(core::byte_view tables, const std::array<std::uint16_t, 16>& octants);

    std::int16_t sin(std::uint16_t angle) const;
    std::int16_t cos(std::uint16_t angle) const;
    /// x * sin(angle) and x * cos(angle), rounded as the original does.
    std::int16_t scaled_sin(std::int16_t x, std::uint16_t angle) const;
    std::int16_t scaled_cos(std::int16_t x, std::uint16_t angle) const;
    /// The angle of the vector (x, y) measured from the x axis.
    std::uint16_t atan2(std::int16_t y, std::int16_t x) const;
    /// Approximate length of (a, b), and of (a, b, c).
    std::uint16_t length2(std::int16_t a, std::int16_t b) const;
    std::uint16_t length3(std::int16_t a, std::int16_t b, std::int16_t c) const;
    /// A smooth function of |v| (the original's perspective scaling table), sign preserved.
    std::int16_t scale_lookup(std::int16_t v) const;

private:
    std::int16_t word(std::uint16_t offset) const;
    std::int16_t sin_or_cos(std::uint16_t angle, bool cosine) const;
    std::vector<std::uint8_t> tables_;
    std::array<std::uint16_t, 16> octants_;
};

} // namespace starspeed::games::space3d
