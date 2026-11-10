#include "games/common/space3d/trig.h"

#include <algorithm>
#include <stdexcept>

namespace starspeed::games::space3d {

namespace {
constexpr std::size_t table_size = 0x3A04;
}

trig::trig(core::byte_view tables, const std::array<std::uint16_t, 16>& octants)
    : tables_(tables.begin(), tables.end()), octants_(octants) {
    if (tables_.size() < table_size)
        throw std::invalid_argument("trig: the table block is too short");
}

std::int16_t trig::word(std::uint16_t offset) const {
    return static_cast<std::int16_t>(tables_[offset] | tables_[std::size_t{offset} + 1] << 8);
}

// Quarter-wave lookup shared by sin and cos: the index is angle bits 2..11, mirrored in the second
// quarter and negated in the second half.
std::int16_t trig::sin_or_cos(std::uint16_t angle, bool cosine) const {
    std::uint16_t index = angle >> 2;
    const bool mirror = (angle & 0x4000) != 0;
    if (cosine ? !mirror : mirror)
        index = static_cast<std::uint16_t>(~index);
    std::int16_t v = word(index & 0xffe);
    auto high = static_cast<std::uint8_t>(angle >> 8);
    if (cosine)
        high = static_cast<std::uint8_t>(high + 0x40);
    if (high & 0x80)
        v = static_cast<std::int16_t>(-v);
    return v;
}

std::int16_t trig::sin(std::uint16_t angle) const {
    return sin_or_cos(angle, false);
}
std::int16_t trig::cos(std::uint16_t angle) const {
    return sin_or_cos(angle, true);
}

namespace {
std::int16_t scale_product(std::int32_t product) {
    auto r = static_cast<std::uint16_t>(static_cast<std::uint32_t>(product) << 1 >> 16);
    if (product & 0x8000)
        r |= 1;
    return static_cast<std::int16_t>(r);
}
} // namespace

std::int16_t trig::scaled_sin(std::int16_t x, std::uint16_t angle) const {
    return scale_product(std::int32_t{sin(angle)} * x);
}

std::int16_t trig::scaled_cos(std::int16_t x, std::uint16_t angle) const {
    return scale_product(std::int32_t{cos(angle)} * x);
}

std::uint16_t trig::atan2(std::int16_t y, std::int16_t x) const {
    std::uint16_t octant = 0;
    auto cx = static_cast<std::uint16_t>(x);
    auto dx = static_cast<std::uint16_t>(y);
    if (static_cast<std::int16_t>(cx) < 0) {
        octant += 8;
        cx = static_cast<std::uint16_t>(-static_cast<std::int16_t>(cx));
    }
    if (static_cast<std::int16_t>(dx) < 0) {
        octant += 4;
        dx = static_cast<std::uint16_t>(-static_cast<std::int16_t>(dx));
    }
    if (cx < dx) {
        octant += 2;
        std::swap(cx, dx);
    }
    const std::uint16_t base = octants_[octant / 2]; // octant counts in bytes of the 16-bit table
    std::uint16_t index;
    if (dx < cx && cx != 0) {
        const auto q = static_cast<std::uint16_t>((std::uint32_t{dx} << 16) / cx);
        index = static_cast<std::uint16_t>((((q >> 8) << 4) | ((q & 0xff) >> 4)) << 1);
    } else {
        index = 0x1ffe;
    }
    const auto step = static_cast<std::uint16_t>(word(static_cast<std::uint16_t>(index + 0x1000)));
    if (static_cast<std::int8_t>(static_cast<std::uint8_t>(base)) < 0)
        return static_cast<std::uint16_t>((base & 0xff00) - step);
    return static_cast<std::uint16_t>((base & 0xff00) + step);
}

std::int16_t trig::scale_lookup(std::int16_t v) const {
    const auto a = static_cast<std::uint16_t>(v < 0 ? -v : v);
    const std::int16_t r = word(static_cast<std::uint16_t>(0x3202 + ((a >> 4) & 0x7fe)));
    return v < 0 ? static_cast<std::int16_t>(-r) : r;
}

std::uint16_t trig::length2(std::int16_t a, std::int16_t b) const {
    const auto x = static_cast<std::uint16_t>(a < 0 ? -a : a);
    const auto y = static_cast<std::uint16_t>(b < 0 ? -b : b);
    std::uint16_t big;
    std::uint16_t factor;
    if (x == y) {
        big = x;
        factor = static_cast<std::uint16_t>(word(0x3200));
    } else {
        big = std::max(x, y);
        const std::uint16_t small = std::min(x, y);
        const auto q = static_cast<std::uint16_t>((std::uint32_t{small} << 16) / big);
        factor =
            static_cast<std::uint16_t>(word(static_cast<std::uint16_t>(0x3000 + ((q >> 8) << 1))));
    }
    auto r = static_cast<std::uint16_t>((std::uint32_t{factor} * big) >> 16);
    r = static_cast<std::uint16_t>(r + big);
    if (r < big) // carry: saturate at the larger operand
        r = big;
    return r;
}

std::uint16_t trig::length3(std::int16_t a, std::int16_t b, std::int16_t c) const {
    const auto ab = static_cast<std::int16_t>(length2(a, b));
    if (ab >= 0)
        return length2(ab, c);
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(c < 0 ? -c : c) / 2 +
                                      static_cast<std::uint16_t>(ab));
}

} // namespace starspeed::games::space3d
