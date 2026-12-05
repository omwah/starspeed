#include "games/common/screens/scenery_sun.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

namespace starspeed::games::screens {

namespace {

using vec = std::array<std::int64_t, 3>;

/// sin(d degrees) * 32768, rounded, for d from 0 to 90.
constexpr std::array<std::int32_t, 91> sine_table = {
    0,     572,   1144,  1715,  2286,  2856,  3425,  3993,  4560,  5126,  5690,  6252,  6813,
    7371,  7927,  8481,  9032,  9580,  10126, 10668, 11207, 11743, 12275, 12803, 13328, 13848,
    14365, 14876, 15384, 15886, 16384, 16877, 17364, 17847, 18324, 18795, 19261, 19720, 20174,
    20622, 21063, 21498, 21926, 22348, 22763, 23170, 23571, 23965, 24351, 24730, 25102, 25466,
    25822, 26170, 26510, 26842, 27166, 27482, 27789, 28088, 28378, 28660, 28932, 29197, 29452,
    29698, 29935, 30163, 30382, 30592, 30792, 30983, 31164, 31336, 31499, 31651, 31795, 31928,
    32052, 32166, 32270, 32365, 32449, 32524, 32588, 32643, 32688, 32723, 32748, 32763, 32768};

/// `a / b` to the nearest whole number, halves away from nought (`b` over 0).
std::int64_t divided(std::int64_t a, std::int64_t b) {
    const std::int64_t half = b / 2;
    return a >= 0 ? (a + half) / b : -((-a + half) / b);
}

/// The whole-number square root of `n` (the largest r with r * r <= n).
std::int64_t root(std::int64_t n) {
    std::int64_t r = 0, bit = std::int64_t{1} << 62;
    while (bit > n)
        bit >>= 2;
    while (bit) {
        if (n >= r + bit) {
            n -= r + bit;
            r = (r >> 1) + bit;
        } else
            r >>= 1;
        bit >>= 2;
    }
    return r;
}

/// The length of a vector of three parts of at most 2^31 in size, times 4096 (a square root of the
/// squares times 2^24, so that a short one keeps its places), at least 1.
std::int64_t length_4096(std::int64_t x, std::int64_t y, std::int64_t z) {
    return std::max<std::int64_t>(1, root((x * x + y * y + z * z) << 24));
}

/// `v` made of length 65536.
vec unit(const vec& v) {
    const auto n = length_4096(v[0], v[1], v[2]);
    return {divided(v[0] * (std::int64_t{1} << 28), n), divided(v[1] * (std::int64_t{1} << 28), n),
            divided(v[2] * (std::int64_t{1} << 28), n)};
}

vec cross(const vec& a, const vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

} // namespace

int sun_sine(int degrees) {
    return sine_table[static_cast<std::size_t>(std::clamp(degrees, 0, 90))];
}

int sun_cosine(int degrees) {
    return sun_sine(90 - std::clamp(degrees, 0, 90));
}

std::array<std::int32_t, 3> sun_direction(const std::array<int, 3>& world,
                                          const std::array<int, 2>& light, int degrees) {
    const vec d{world[0], world[1], world[2]};
    // (The ship's right when it is level and faces the world: d x up, or (1, 0, 0) straight up or
    // down; and its up, right x d. Both made of length 1.)
    vec right = cross(d, {0, 0, 1});
    if (right[0] == 0 && right[1] == 0)
        right = {1, 0, 0};
    const vec dh = unit(d), rh = unit(right);
    // (right x d, from the two of length 1: of length 1 as the two are at a right angle.)
    vec ah = cross(rh, dh);
    for (auto& part : ah)
        part = divided(part, 65536);
    // (The light, made of length 1, on those two.)
    const std::int64_t ln = length_4096(light[0], light[1], 0);
    const std::int64_t lx = divided(std::int64_t{light[0]} * (std::int64_t{1} << 28), ln);
    const std::int64_t ly = divided(std::int64_t{light[1]} * (std::int64_t{1} << 28), ln);
    vec side;
    for (int i = 0; i < 3; ++i)
        side[static_cast<std::size_t>(i)] = divided(
            lx * rh[static_cast<std::size_t>(i)] - ly * ah[static_cast<std::size_t>(i)], 65536);
    const std::int64_t c = sun_cosine(degrees), s = sun_sine(degrees);
    vec at;
    for (std::size_t i = 0; i < 3; ++i)
        at[i] = c * dh[i] + s * side[i];
    const std::int64_t most =
        std::max({std::abs(at[0]), std::abs(at[1]), std::abs(at[2]), std::int64_t{1}});
    return {static_cast<std::int32_t>(divided(at[0] * 30000, most)),
            static_cast<std::int32_t>(divided(at[1] * 30000, most)),
            static_cast<std::int32_t>(divided(at[2] * 30000, most))};
}

std::array<int, 2> sun_shift(int focal, const std::array<int, 2>& light, int degrees) {
    const std::int64_t ln = length_4096(light[0], light[1], 0);
    const std::int64_t reach =
        std::int64_t{focal} * sun_sine(degrees) * 1024 / (2 * std::max(1, sun_cosine(degrees)));
    return {static_cast<int>(divided(reach * light[0] * 4, ln)),
            static_cast<int>(divided(reach * light[1] * 4, ln))};
}

} // namespace starspeed::games::screens
