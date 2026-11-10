#pragma once

#include "core/wrap.h"

#include <cstdint>
#include <numbers>

namespace starspeed::core {

/// An angle in 16-bit "turns": the full circle is 65536 units and arithmetic
/// wraps around, so adding two angles never overflows. In the game's
/// coordinate convention 0 is +y, 0x4000 is +x, 0x8000 is -y, 0xC000 is -x.
class angle16 {
public:
    constexpr angle16() = default;
    static constexpr angle16 from_raw(std::uint16_t r) noexcept { return angle16{wrap_u16(r)}; }
    static constexpr angle16 from_radians(double r) noexcept {
        const double turns = r / (2.0 * std::numbers::pi);
        return from_raw(static_cast<std::uint16_t>(
            static_cast<std::int64_t>(turns * 65536.0 + (turns < 0 ? -0.5 : 0.5))));
    }

    constexpr std::uint16_t raw() const noexcept { return v_.value(); }
    constexpr double radians() const noexcept {
        return static_cast<double>(raw()) * 2.0 * std::numbers::pi / 65536.0;
    }
    /// Signed view, in [-0x8000, 0x7FFF]: the shortest way round.
    constexpr std::int16_t signed_raw() const noexcept { return static_cast<std::int16_t>(raw()); }

    friend constexpr angle16 operator+(angle16 a, angle16 b) noexcept {
        return angle16{a.v_ + b.v_};
    }
    friend constexpr angle16 operator-(angle16 a, angle16 b) noexcept {
        return angle16{a.v_ - b.v_};
    }
    friend constexpr bool operator==(angle16, angle16) = default;

private:
    constexpr explicit angle16(wrap_u16 v) noexcept : v_(v) {}
    wrap_u16 v_;
};

} // namespace starspeed::core
