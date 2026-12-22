#pragma once
// Small helpers every species' AI uses, kept in one place.
#include "games/common/combat/fight_object.h"
#include "games/common/flight/flight_math.h"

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

/// The room between two things, by the original's estimate of distance: across the second and
/// third axes first, then with the first; each thing's own size is taken off.
inline std::int16_t gap_between(const object& self, const object& other) {
    using M = flight::flight_math;
    const auto across = static_cast<std::int16_t>(M::distance(w16(self.y - other.y), w16(self.z - other.z)));
    return w16(static_cast<std::int16_t>(M::distance(w16(self.x - other.x), across)) - self.radius - other.radius);
}

} // namespace starspeed::games::combat
