#pragma once

#include <compare>
#include <concepts>
#include <cstdint>
#include <type_traits>

namespace starspeed::core {

/// An integer with defined wrap-around arithmetic.
///
/// The original game was 16-bit code that relied on results wrapping modulo
/// 2^16 (and 2^32 for longs). Signed overflow is undefined behaviour in C++,
/// so this type does the arithmetic on the unsigned counterpart and converts
/// back, giving two's-complement wrapping on every platform. Only operations
/// that stay within the type are provided; widening is explicit (`widen`).
template <std::integral T> class wrap {
public:
    using value_type = T;
    using unsigned_type = std::make_unsigned_t<T>;

    constexpr wrap() = default;
    /// Converts from any integer, truncating to the width of T like a C cast.
    template <std::integral U>
    constexpr explicit wrap(U v) noexcept : v_(static_cast<T>(static_cast<unsigned_type>(v))) {}

    constexpr T value() const noexcept { return v_; }

    friend constexpr wrap operator+(wrap a, wrap b) noexcept { return wrap(u(a) + u(b)); }
    friend constexpr wrap operator-(wrap a, wrap b) noexcept { return wrap(u(a) - u(b)); }
    // (Two 16-bit values would be multiplied as `int`, which 0xFFFF times itself overflows.)
    friend constexpr wrap operator*(wrap a, wrap b) noexcept {
        using wide = std::common_type_t<unsigned_type, unsigned>;
        return wrap(static_cast<wide>(u(a)) * static_cast<wide>(u(b)));
    }
    constexpr wrap operator-() const noexcept { return wrap(unsigned_type(0) - u(*this)); }

    constexpr wrap& operator+=(wrap o) noexcept { return *this = *this + o; }
    constexpr wrap& operator-=(wrap o) noexcept { return *this = *this - o; }
    constexpr wrap& operator*=(wrap o) noexcept { return *this = *this * o; }

    friend constexpr auto operator<=>(wrap, wrap) = default;

private:
    // Unsigned arithmetic is promoted to int for narrow types; the explicit
    // cast back keeps the modulo-2^N result.
    static constexpr unsigned_type u(wrap w) noexcept { return static_cast<unsigned_type>(w.v_); }

    T v_{};
};

using wrap_i16 = wrap<std::int16_t>;
using wrap_u16 = wrap<std::uint16_t>;
using wrap_i32 = wrap<std::int32_t>;
using wrap_u32 = wrap<std::uint32_t>;

} // namespace starspeed::core
