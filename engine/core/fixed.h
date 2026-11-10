#pragma once

#include <cstdint>

namespace starspeed::core {

/// A binary fixed-point number: a raw integer with `frac_bits` fractional bits.
///
/// Rounding rules (documented because the original's results depend on them):
///  - multiplication forms the full-width product and then shifts right
///    arithmetically, i.e. rounds toward negative infinity (floor);
///  - division shifts the dividend left first, then divides, i.e. truncates
///    toward zero like the CPU's IDIV.
/// Addition and subtraction wrap in the raw width, like the original's 16-bit
/// arithmetic. `Raw` is the storage type, `Wide` the intermediate type.
template <class Raw, int FracBits, class Wide>
class fixed {
public:
    static constexpr int frac_bits = FracBits;

    constexpr fixed() = default;
    static constexpr fixed from_raw(Raw r) noexcept {
        fixed f;
        f.raw_ = r;
        return f;
    }
    static constexpr fixed from_int(Raw whole) noexcept {
        return from_raw(static_cast<Raw>(static_cast<Wide>(whole) * (Wide{1} << FracBits)));
    }

    constexpr Raw raw() const noexcept { return raw_; }
    constexpr double to_double() const noexcept {
        return static_cast<double>(raw_) / static_cast<double>(Wide{1} << FracBits);
    }

    friend constexpr fixed operator+(fixed a, fixed b) noexcept {
        return from_raw(static_cast<Raw>(a.raw_ + b.raw_));
    }
    friend constexpr fixed operator-(fixed a, fixed b) noexcept {
        return from_raw(static_cast<Raw>(a.raw_ - b.raw_));
    }
    friend constexpr fixed operator*(fixed a, fixed b) noexcept {
        return from_raw(static_cast<Raw>((static_cast<Wide>(a.raw_) * b.raw_) >> FracBits));
    }
    friend constexpr fixed operator/(fixed a, fixed b) noexcept {
        return from_raw(static_cast<Raw>((static_cast<Wide>(a.raw_) << FracBits) / b.raw_));
    }

    friend constexpr bool operator==(fixed, fixed) = default;
    friend constexpr auto operator<=>(fixed, fixed) = default;

private:
    Raw raw_{};
};

/// 16-bit signed values with 15 / 14 fractional bits (the original's "Q15" and "Q14").
using q15 = fixed<std::int16_t, 15, std::int32_t>;
using q14 = fixed<std::int16_t, 14, std::int32_t>;
/// 16.16 signed fixed point in 32 bits.
using q16_16 = fixed<std::int32_t, 16, std::int64_t>;

}  // namespace starspeed::core
