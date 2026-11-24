#pragma once
// Small helpers every race's AI uses, kept in one place.
#include <cstdint>

namespace starspeed::games::combat {

/// The original's 16-bit arithmetic: a wider result is cut to 16 bits.
inline std::int16_t w16(int v) {
    return static_cast<std::int16_t>(v);
}

/// Absolute value with the original's wrap (the most negative value stays negative).
inline std::int16_t abs16(std::int16_t v) {
    return v < 0 ? w16(-v) : v;
}

} // namespace starspeed::games::combat
