#include "games/common/combat/wide/wide_math.h"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace starspeed::games::combat::wide {

namespace {

#include "games/common/combat/wide/wide_tables.inc"

constexpr std::int64_t quarter_turn = std::int64_t{1} << 30;

/// Which way a positive roll tips the body's right side: +1 would raise it (and lower the left), -1
/// lowers it (and raises the left). The value is -1: with the flat world's roll angle seen as its
/// camera sees it (the test that compares the two), a positive roll lowers the right side.
constexpr int roll_sense = -1;

/// `v` as an unsigned magnitude (safe for the most negative value).
std::uint64_t magnitude(std::int64_t v) {
    return v < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
}

/// `num / den` for den > 0, rounded to the nearest, halves away from zero.
std::int64_t rounded_div(std::int64_t num, std::int64_t den) {
    const std::int64_t half = den / 2;
    return num >= 0 ? (num + half) / den : -((-num + half) / den);
}

/// The components of `v` shifted down (magnitudes truncated) until the largest is at most 2^31; the
/// shift is in `by`.
vec64 fitted(const vec64& v, int& by) {
    const std::uint64_t most = std::max({magnitude(v.x), magnitude(v.y), magnitude(v.z)});
    by = 0;
    while ((most >> by) > (std::uint64_t{1} << 31))
        ++by;
    const auto down = [by](std::int64_t c) {
        const auto m = static_cast<std::int64_t>(magnitude(c) >> by);
        return c < 0 ? -m : m;
    };
    return {down(v.x), down(v.y), down(v.z)};
}

/// The matrix of a body-axes turn about one axis (0 right, 1 ahead, 2 up) by `a`, columns the new
/// axes in the old.
mat axis_turn(int axis, angle a) {
    const std::int32_t c = cos30(a), s = sin30(a);
    switch (axis) {
    case 0: // pitch: ahead rises
        return {one, 0, 0, 0, c, -s, 0, s, c};
    case 1: // roll: with roll_sense -1 a positive roll lowers the right side
        return {c, 0, -roll_sense * s, 0, one, 0, roll_sense * s, 0, c};
    default: // yaw: ahead goes to the right
        return {c, s, 0, -s, c, 0, 0, 0, one};
    }
}

std::int64_t dot30(const vec& a, const vec& b) {
    return mul30(a.x, b.x) + mul30(a.y, b.y) + mul30(a.z, b.z);
}

vec column(const mat& m, int c) {
    return {m[static_cast<std::size_t>(c)], m[static_cast<std::size_t>(3 + c)],
            m[static_cast<std::size_t>(6 + c)]};
}

} // namespace

std::uint64_t isqrt64(std::uint64_t n) {
    // The digit-by-digit method: one bit of the root a step, from the top.
    std::uint64_t root = 0, bit = std::uint64_t{1} << 62;
    while (bit > n)
        bit >>= 2;
    while (bit != 0) {
        if (n >= root + bit) {
            n -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
        bit >>= 2;
    }
    return root;
}

std::int32_t sin30(angle a) {
    const std::uint32_t quadrant = a >> 30;
    std::uint32_t phase = a & ((std::uint32_t{1} << 30) - 1);
    if ((quadrant & 1) != 0)
        phase = (std::uint32_t{1} << 30) - phase;
    const std::uint32_t index = phase >> 18;
    const std::int64_t t = phase & ((std::uint32_t{1} << 18) - 1);
    std::int64_t value = sine_quarter[index];
    if (index < 4096) {
        // The chord to the next entry, then the sine's own curve between the two (its second
        // derivative is minus itself): t * (1 - t) / 2 of the step's square times the sine.
        const std::int64_t rise = sine_quarter[index + 1] - sine_quarter[index];
        value += (rise * t + (std::int64_t{1} << 17)) >> 18;
        const std::int64_t u = t * ((std::int64_t{1} << 18) - t);
        const std::int64_t v = (u * sine_curve_q40) >> 26;
        value += (v * value + (std::int64_t{1} << 50)) >> 51;
        value = std::min(value, quarter_turn);
    }
    return static_cast<std::int32_t>(quadrant >= 2 ? -value : value);
}

std::int32_t cos30(angle a) {
    return sin30(a + (angle{1} << 30));
}

angle atan2_turn(std::int64_t y, std::int64_t x) {
    const std::uint64_t ay = magnitude(y), ax = magnitude(x);
    // The angle `inside` a quadrant, 0..2^30, from the long leg `ay` toward the other.
    std::uint32_t inside;
    if (ax == 0) {
        inside = 0;
    } else if (ay == 0) {
        inside = 1u << 30;
    } else if (ax == ay) {
        inside = 1u << 29;
    } else {
        // Scale both legs to about 2^60 (without losing a bit when scaling up), then rotate the
        // point onto the +y axis by the steps of atan(2^-i), the angle carrying 16 bits below the
        // unit.
        const std::uint64_t most = std::max(ax, ay);
        int top = 0;
        while ((most >> top) > 1)
            ++top;
        const int shift = 60 - top;
        std::int64_t a = static_cast<std::int64_t>(shift >= 0 ? ay << shift : ay >> -shift);
        std::int64_t b = static_cast<std::int64_t>(shift >= 0 ? ax << shift : ax >> -shift);
        std::int64_t z = 0;
        for (int i = 0; i < 32; ++i) {
            const std::int64_t da = b >> i, db = a >> i;
            if (b >= 0) {
                a += da, b -= db, z += arctan_turns[i];
            } else {
                a -= da, b += db, z -= arctan_turns[i];
            }
        }
        inside = static_cast<std::uint32_t>((z + (std::int64_t{1} << 15)) >> 16);
    }
    if (x >= 0 && y >= 0)
        return inside;
    if (x >= 0)
        return (angle{1} << 31) - inside;
    if (y < 0)
        return (angle{1} << 31) + inside;
    return 0u - inside;
}

std::uint64_t mul_div(std::uint64_t a, std::uint64_t b, std::uint64_t c) {
    constexpr std::uint64_t low = 0xFFFFFFFFull;
    const std::uint64_t a0 = a & low, a1 = a >> 32, b0 = b & low, b1 = b >> 32;
    const std::uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    const std::uint64_t mid = (p00 >> 32) + (p01 & low) + (p10 & low);
    const std::uint64_t lo = (p00 & low) | (mid << 32);
    const std::uint64_t hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
    // (Schoolbook division a bit at a time: the remainder stays below `c`, so it is below 2^63
    // and doubling it cannot wrap.)
    std::uint64_t q_hi = 0, q_lo = 0, r = 0;
    for (int i = 127; i >= 0; --i) {
        const std::uint64_t bit = i >= 64 ? (hi >> (i - 64)) & 1 : (lo >> i) & 1;
        r = (r << 1) | bit;
        if (r >= c) {
            r -= c;
            (i >= 64 ? q_hi : q_lo) |= std::uint64_t{1} << (i & 63);
        }
    }
    return q_hi != 0 ? ~std::uint64_t{0} : q_lo;
}

std::int64_t mul30(std::int64_t a, std::int64_t b) {
    constexpr std::uint64_t half = std::uint64_t{1} << 29, low = 0xFFFFFFFFull;
    const std::uint64_t ua = magnitude(a), ub = magnitude(b);
    const bool negative = (a < 0) != (b < 0);
    std::uint64_t result;
    if (ua == 0 || ub <= (std::uint64_t{1} << 63) / ua - 1) {
        // (The usual case: the product is below 2^63 and so is its rounding.)
        result = (ua * ub + half) >> 30;
    } else {
        // The product in 128 bits, from 32-bit limbs, then rounded and shifted.
        const std::uint64_t a0 = ua & low, a1 = ua >> 32, b0 = ub & low, b1 = ub >> 32;
        const std::uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
        const std::uint64_t mid = (p00 >> 32) + (p01 & low) + (p10 & low);
        std::uint64_t lo = (p00 & low) | (mid << 32);
        std::uint64_t hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
        lo += half;
        hi += lo < half ? 1 : 0;
        result = hi >= (std::uint64_t{1} << 30) ? ~std::uint64_t{0} : (hi << 34) | (lo >> 30);
    }
    constexpr auto most = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    const auto cut = static_cast<std::int64_t>(std::min(result, most));
    return negative ? -cut : cut;
}

std::int64_t length(const vec64& v) {
    int by = 0;
    const vec64 f = fitted(v, by);
    const auto sum = static_cast<std::uint64_t>(f.x * f.x) + static_cast<std::uint64_t>(f.y * f.y) +
                     static_cast<std::uint64_t>(f.z * f.z);
    const auto root = static_cast<std::int64_t>(isqrt64(sum));
    if (root > (std::numeric_limits<std::int64_t>::max() >> by))
        return std::numeric_limits<std::int64_t>::max();
    return root << by;
}

vec unit30(const vec64& v) {
    int by = 0;
    vec64 f = fitted(v, by);
    // (A short vector is scaled up first, which loses nothing and keeps the root's rounding small
    // beside it.)
    const std::uint64_t most = std::max({magnitude(f.x), magnitude(f.y), magnitude(f.z)});
    if (most == 0)
        return {};
    int up = 0;
    while ((most << up) < (std::uint64_t{1} << 30))
        ++up;
    f = {f.x * (std::int64_t{1} << up), f.y * (std::int64_t{1} << up),
         f.z * (std::int64_t{1} << up)};
    const auto sum = static_cast<std::uint64_t>(f.x * f.x) + static_cast<std::uint64_t>(f.y * f.y) +
                     static_cast<std::uint64_t>(f.z * f.z);
    const auto len = static_cast<std::int64_t>(isqrt64(sum));
    return {static_cast<std::int32_t>(rounded_div(f.x * one, len)),
            static_cast<std::int32_t>(rounded_div(f.y * one, len)),
            static_cast<std::int32_t>(rounded_div(f.z * one, len))};
}

vec64 rotate(const mat& m, const vec64& b) {
    return {mul30(m[0], b.x) + mul30(m[1], b.y) + mul30(m[2], b.z),
            mul30(m[3], b.x) + mul30(m[4], b.y) + mul30(m[5], b.z),
            mul30(m[6], b.x) + mul30(m[7], b.y) + mul30(m[8], b.z)};
}

vec64 unrotate(const mat& m, const vec64& w) {
    return {mul30(m[0], w.x) + mul30(m[3], w.y) + mul30(m[6], w.z),
            mul30(m[1], w.x) + mul30(m[4], w.y) + mul30(m[7], w.z),
            mul30(m[2], w.x) + mul30(m[5], w.y) + mul30(m[8], w.z)};
}

mat multiply(const mat& a, const mat& b) {
    mat out{};
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            out[r * 3 + c] =
                static_cast<std::int32_t>(mul30(a[r * 3], b[c]) + mul30(a[r * 3 + 1], b[3 + c]) +
                                          mul30(a[r * 3 + 2], b[6 + c]));
    return out;
}

mat from_angles(angle heading, angle pitch, angle roll) {
    return multiply(multiply(axis_turn(2, heading), axis_turn(0, pitch)), axis_turn(1, roll));
}

void angles_of(const mat& m, angle& heading, angle& pitch, angle& roll) {
    const std::int64_t ax = m[1], ay = m[4], az = m[7];
    const auto level =
        static_cast<std::int64_t>(isqrt64(static_cast<std::uint64_t>(ax * ax + ay * ay)));
    if (level < (std::int64_t{1} << 16)) {
        // Straight up or down: the heading is the right column's, and the roll is taken as nothing.
        pitch = az > 0 ? angle{1} << 30 : angle{3} << 30;
        roll = 0;
        heading = atan2_turn(m[0], -static_cast<std::int64_t>(m[3]));
        return;
    }
    heading = atan2_turn(ay, ax);
    pitch = atan2_turn(level, az);
    // (The up column's z is cos(roll) * cos(pitch) and the right column's is roll_sense * sin(roll)
    // * cos(pitch).)
    roll = atan2_turn(m[8], roll_sense * static_cast<std::int64_t>(m[6]));
}

mat turned(const mat& m, angle yaw, angle pitch, angle roll) {
    mat out = m;
    if (roll != 0)
        out = multiply(out, axis_turn(1, roll));
    if (pitch != 0)
        out = multiply(out, axis_turn(0, pitch));
    if (yaw != 0)
        out = multiply(out, axis_turn(2, yaw));
    return out;
}

mat orthonormal(const mat& m) {
    const vec ahead = unit30({m[1], m[4], m[7]});
    // The right column without its share along `ahead`.
    const vec right0 = column(m, 0);
    const std::int64_t along = dot30(right0, ahead);
    vec64 side{right0.x - mul30(along, ahead.x), right0.y - mul30(along, ahead.y),
               right0.z - mul30(along, ahead.z)};
    if (side.x == 0 && side.y == 0 && side.z == 0) {
        // The two columns lay on one line: any perpendicular will do, here one of the world's axes
        // crossed with it.
        const std::int64_t ax = magnitude(ahead.x), ay = magnitude(ahead.y);
        side = ax <= ay ? vec64{0, ahead.z, -static_cast<std::int64_t>(ahead.y)}
                        : vec64{-static_cast<std::int64_t>(ahead.z), 0, ahead.x};
    }
    const vec right = unit30(side);
    const vec up{static_cast<std::int32_t>(mul30(right.y, ahead.z) - mul30(right.z, ahead.y)),
                 static_cast<std::int32_t>(mul30(right.z, ahead.x) - mul30(right.x, ahead.z)),
                 static_cast<std::int32_t>(mul30(right.x, ahead.y) - mul30(right.y, ahead.x))};
    return {right.x, ahead.x, up.x, right.y, ahead.y, up.y, right.z, ahead.z, up.z};
}

} // namespace starspeed::games::combat::wide
