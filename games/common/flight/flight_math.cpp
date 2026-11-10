#include "games/common/flight/flight_math.h"

#include <algorithm>
#include <cstdlib>

namespace starspeed::games::flight {

flight_math::flight_math(core::byte_view table) {
    for (std::size_t i = 0; i < table_entries && 2 * i + 1 < table.size(); ++i)
        table_[i] = static_cast<std::int16_t>(table[2 * i] | table[2 * i + 1] << 8);
}

std::int16_t flight_math::sin(std::uint16_t angle) const {
    const unsigned hi = angle >> 8, lo = angle & 0xFF;
    const std::int16_t a = table_[hi], b = table_[hi + 1];
    const auto product =
        static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(b - a)) *
                                   static_cast<std::int32_t>(lo));
    const auto middle = static_cast<std::uint16_t>(product >> 8);
    const auto round = static_cast<std::uint16_t>((product >> 7) & 1);
    return static_cast<std::int16_t>(a + middle + round);
}

std::int16_t flight_math::mul(std::int16_t a, std::int16_t b) {
    const auto p = static_cast<std::uint32_t>(static_cast<std::int32_t>(a) * b);
    return static_cast<std::int16_t>(static_cast<std::uint16_t>(p >> 15) + ((p >> 14) & 1));
}

std::int16_t flight_math::arcsin(std::int16_t v) const {
    if (v == -0x8000)
        return -0x4000;
    const int magnitude = v < 0 ? -v : v;
    // Start one entry past the quarter-wave index and walk down to the entry at or below it.
    int k = (magnitude >> 9) + 1;
    for (; k >= 0; --k) {
        if (k >= static_cast<int>(table_entries) - 1 ||
            table_[static_cast<std::size_t>(k)] > magnitude)
            continue;
        const int step =
            table_[static_cast<std::size_t>(k) + 1] - table_[static_cast<std::size_t>(k)];
        if (step == 0)
            return 0x4000; // flat top of the wave (the original would spin here)
        const int rest = magnitude - table_[static_cast<std::size_t>(k)];
        const auto angle = static_cast<std::int16_t>(rest * 256 / step + k * 0x100);
        return v < 0 ? static_cast<std::int16_t>(-angle) : angle;
    }
    return 0;
}

std::int16_t flight_math::signed_ratio(std::int16_t a, std::int16_t b) {
    const int sign_a = a < 0 ? -1 : 1, sign_b = b < 0 ? -1 : 1;
    const auto ua = static_cast<std::int16_t>(a < 0 ? -a : a);
    const auto ub = static_cast<std::int16_t>(b < 0 ? -b : b);
    // (|a| << 16) / |b| as an unsigned 32-bit division by a sign-extended divisor.
    const std::uint32_t dividend = static_cast<std::uint32_t>(static_cast<std::uint16_t>(ua)) << 16;
    const std::uint32_t divisor = static_cast<std::uint32_t>(static_cast<std::int32_t>(ub));
    const std::uint32_t quotient = divisor == 0 ? 0 : dividend / divisor;
    const auto half =
        static_cast<std::int16_t>(((quotient & 0x10000) ? 0x8000u : 0u) | (quotient & 0xFFFF) >> 1);
    return static_cast<std::int16_t>(half * sign_a * sign_b);
}

std::int16_t flight_math::heading_to(std::int16_t x, std::int16_t y) {
    if (x == 0)
        return y > 0 ? 0 : static_cast<std::int16_t>(-0x8000);
    if (y == 0)
        return x > 0 ? 0x4000 : static_cast<std::int16_t>(-0x4000);
    auto abs16 = [](std::int16_t v) { return static_cast<std::int16_t>(v < 0 ? -v : v); };
    // The ratio of the shorter leg to the longer, in Q14, then a polynomial for the angle.
    const bool y_shorter = abs16(y) < abs16(x);
    const std::int32_t shorter = y_shorter ? abs16(y) : abs16(x);
    const std::int32_t longer = y_shorter ? abs16(x) : abs16(y);
    const auto numerator = static_cast<std::int32_t>(static_cast<std::uint32_t>(shorter) << 14);
    const auto q = static_cast<std::int16_t>(numerator / longer);
    const std::int32_t distance_from_peak = abs16(static_cast<std::int16_t>(0x1333 - q));
    const std::int32_t span = 0x2800 - ((distance_from_peak * 0xB00) >> 14);
    const auto product =
        static_cast<std::int32_t>(static_cast<std::uint32_t>(span) *
                                  static_cast<std::uint32_t>(static_cast<std::int32_t>(q)));
    const auto t = static_cast<std::int16_t>(product >> 14);
    if (x < 1) {
        if (0 < y)
            return y_shorter ? static_cast<std::int16_t>(t - 0x4000)
                             : static_cast<std::int16_t>(-t);
        if (!y_shorter)
            return static_cast<std::int16_t>(t - 0x8000);
        return static_cast<std::int16_t>(-0x4000 - t);
    }
    if (y < 1)
        return y_shorter ? static_cast<std::int16_t>(t + 0x4000)
                         : static_cast<std::int16_t>(-0x8000 - t);
    return y_shorter ? static_cast<std::int16_t>(0x4000 - t) : t;
}

std::uint16_t flight_math::distance(std::int16_t x, std::int16_t y) {
    auto a = static_cast<std::uint16_t>(x < 0 ? -x : x),
         b = static_cast<std::uint16_t>(y < 0 ? -y : y);
    if (a < b)
        std::swap(a, b);
    auto d = static_cast<std::uint16_t>(a + (b >> 2));
    if (static_cast<std::uint16_t>(2 * b) > a)
        d = static_cast<std::uint16_t>(
            d + (static_cast<std::uint16_t>(3 * static_cast<std::uint16_t>(2 * b - a)) >> 4));
    return static_cast<std::uint16_t>(d - (d >> 6));
}

std::int16_t flight_math::clamp(std::int16_t v, std::int16_t limit) {
    if (v > limit)
        return limit;
    if (v < static_cast<std::int16_t>(-limit))
        return static_cast<std::int16_t>(-limit);
    return v;
}

std::int16_t flight_math::arccos(std::int16_t v) const {
    return static_cast<std::int16_t>(-(arcsin(static_cast<std::int16_t>(v)) - 0x4000));
}

} // namespace starspeed::games::flight
