#include "games/common/combat/wide/gyro.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <limits>

namespace starspeed::games::combat::wide {

namespace {

using i64 = std::int64_t;
using u64 = std::uint64_t;

/// 2^32 / (2 pi) rounded: the 2^32-turn units in a radian.
constexpr i64 units_per_radian = 683565276;

/// The coefficients of the equations are in Q32.
constexpr int coefficient_bits = 32;

/// An unsigned number of 128 bits (the portable way: no compiler extension).
struct u128 {
    u64 hi = 0, lo = 0;
};

u64 magnitude(i64 v) {
    return v < 0 ? u64{0} - static_cast<u64>(v) : static_cast<u64>(v);
}

/// `a * b` in 128 bits, from 32-bit limbs.
u128 mul_wide(u64 a, u64 b) {
    constexpr u64 low = 0xFFFFFFFFull;
    const u64 a0 = a & low, a1 = a >> 32, b0 = b & low, b1 = b >> 32;
    const u64 p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    const u64 mid = (p00 >> 32) + (p01 & low) + (p10 & low);
    return {p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32), (p00 & low) | (mid << 32)};
}

/// `a * b` for a product below 2^128.
u128 times(const u128& a, u64 b) {
    u128 r = mul_wide(a.lo, b);
    r.hi += a.hi * b;
    return r;
}

u128 plus(const u128& a, const u128& b) {
    u128 r{a.hi + b.hi, a.lo + b.lo};
    if (r.lo < a.lo)
        ++r.hi;
    return r;
}

bool below(const u128& a, const u128& b) {
    return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo);
}

/// `n / d` for `d` from 1 to 2^63 - 1, rounded down: the schoolbook method, a bit at a time.
u128 divide(const u128& n, u64 d) {
    u128 q;
    u64 r = 0;
    for (int i = 127; i >= 0; --i) {
        const u64 bit = i >= 64 ? (n.hi >> (i - 64)) & 1 : (n.lo >> i) & 1;
        r = (r << 1) | bit;
        if (r >= d) {
            r -= d;
            (i >= 64 ? q.hi : q.lo) |= u64{1} << (i & 63);
        }
    }
    return q;
}

/// `n` shifted right by `bits` (1 to 63), rounded to the nearest, cut at INT64_MAX.
i64 shifted_round(const u128& n, int bits) {
    const u128 s = plus(n, {0, u64{1} << (bits - 1)});
    const u64 v = (s.lo >> bits) | (s.hi << (64 - bits));
    const bool over = (s.hi >> bits) != 0 || v > static_cast<u64>(std::numeric_limits<i64>::max());
    return over ? std::numeric_limits<i64>::max() : static_cast<i64>(v);
}

/// `n / d` for `d` above 0, to the nearest, halves away from zero.
i64 round_div(i64 n, i64 d) {
    return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

/// `(ka - kb) / kc` in Q32, held to -1 to 1 (for a solid body the difference of two moments is
/// never more than the third).
i64 coefficient(i64 ka, i64 kb, i64 kc) {
    const bool negative = ka < kb;
    const u64 diff = negative ? static_cast<u64>(kb - ka) : static_cast<u64>(ka - kb);
    const u128 q = divide(mul_wide(diff, u64{1} << coefficient_bits), static_cast<u64>(kc));
    const auto v =
        static_cast<i64>(std::min<u64>(q.hi != 0 ? ~u64{0} : q.lo, u64{1} << coefficient_bits));
    return negative ? -v : v;
}

/// The equations of a body: `d s_i = -c_i s_j s_k / units_per_radian` for the spin as it is kept
/// (the yaw axis's sign is opposite to the right-handed one, and that is why every term has the
/// minus), and the moments cut to 32 bits for the energy.
struct equations {
    std::array<i64, 3> c{};
    std::array<u64, 3> k{};
};

equations equations_of(const vec64& radius2) {
    equations e;
    const i64 kx = std::max<i64>(radius2.x, 1), ky = std::max<i64>(radius2.y, 1),
              kz = std::max<i64>(radius2.z, 1);
    e.c = {coefficient(ky, kz, kx), coefficient(kz, kx, ky), coefficient(kx, ky, kz)};
    const i64 most = std::max({kx, ky, kz});
    const int shift = std::max(0, std::bit_width(static_cast<u64>(most)) - 32);
    e.k = {std::max<u64>(1, static_cast<u64>(kx) >> shift),
           std::max<u64>(1, static_cast<u64>(ky) >> shift),
           std::max<u64>(1, static_cast<u64>(kz) >> shift)};
    return e;
}

/// The change of one axis of a spin (units of 2^-16) over a step of `1/steps` frame when the two
/// other axes are `wj2` and `wk2`, each the sum of the two ends of the step (so twice the middle
/// value): `-c * wj * wk / (steps * 2^16 * units_per_radian)` with `wj = wj2 / 2`, rounded.
i64 change(i64 c, i64 wj2, i64 wk2, i64 steps) {
    if (c == 0 || wj2 == 0 || wk2 == 0)
        return 0;
    const bool negative = ((c < 0) != (wj2 < 0)) != (wk2 < 0);
    const u128 num = times(mul_wide(magnitude(wj2), magnitude(wk2)), magnitude(c));
    const u128 q = divide(num, static_cast<u64>(4 * steps) * (u64{1} << spin_fraction_bits) *
                                   static_cast<u64>(units_per_radian));
    const i64 v = shifted_round(q, coefficient_bits);
    return negative ? v : -v;
}

/// `sum K_i w_i^2` for a spin of units of 2^-16 below 2^47 on each axis.
u128 energy(const equations& e, const vec64& w) {
    u128 sum;
    const std::array<i64, 3> v{w.x, w.y, w.z};
    for (std::size_t i = 0; i < 3; ++i)
        sum = plus(sum, times(mul_wide(magnitude(v[i]), magnitude(v[i])), e.k[i]));
    return sum;
}

} // namespace

bool is_anisotropic(const vec64& radius2) {
    return radius2.x != radius2.y || radius2.y != radius2.z;
}

precession precess(const vec64& radius2, const vec& spin, const vec& fraction) {
    precession out;
    out.spin = spin, out.fraction = fraction;
    constexpr i64 too_fast = i64{1} << 30;
    if (!is_anisotropic(radius2) || std::abs(static_cast<i64>(spin.x)) >= too_fast ||
        std::abs(static_cast<i64>(spin.y)) >= too_fast ||
        std::abs(static_cast<i64>(spin.z)) >= too_fast)
        return out;
    // (With two axes at rest nothing moves: every term has the product of two axes in it.)
    const int moving = (spin.x != 0 || fraction.x != 0) + (spin.y != 0 || fraction.y != 0) +
                       (spin.z != 0 || fraction.z != 0);
    if (moving < 2)
        return out;
    const equations e = equations_of(radius2);
    const vec64 start{(static_cast<i64>(spin.x) << spin_fraction_bits) + fraction.x,
                      (static_cast<i64>(spin.y) << spin_fraction_bits) + fraction.y,
                      (static_cast<i64>(spin.z) << spin_fraction_bits) + fraction.z};
    // About a sixteenth of a radian in a step at most.
    const i64 fastest =
        std::max({std::abs(static_cast<i64>(spin.x)), std::abs(static_cast<i64>(spin.y)),
                  std::abs(static_cast<i64>(spin.z))});
    const i64 steps = std::clamp<i64>(1 + fastest / (units_per_radian / 16), 1, 64);
    vec64 w = start;
    vec64 sum2; // the sum over the steps of the two ends of each, for the mean
    for (i64 step = 0; step < steps; ++step) {
        vec64 next = w;
        // The midpoint rule: the new spin is the old one plus the change at the mean of the two.
        // (A step turns by a sixteenth of a radian at most, so the iteration settles in a few
        // rounds; it is held to 24.)
        for (int iteration = 0; iteration < 24; ++iteration) {
            const vec64 m{w.x + next.x, w.y + next.y, w.z + next.z};
            const vec64 moved{w.x + change(e.c[0], m.y, m.z, steps),
                              w.y + change(e.c[1], m.z, m.x, steps),
                              w.z + change(e.c[2], m.x, m.y, steps)};
            const bool settled = moved == next;
            next = moved;
            if (settled)
                break;
        }
        sum2 = {sum2.x + w.x + next.x, sum2.y + w.y + next.y, sum2.z + w.z + next.z};
        w = next;
    }
    // Never more energy than there was (a step that did not settle is the one that could).
    const u128 before = energy(e, start), after = energy(e, w);
    const u128 slack{before.hi >> 20, (before.lo >> 20) | (before.hi << 44)};
    if (below(plus(before, slack), after))
        return out;
    const i64 denominator = 2 * steps * (i64{1} << spin_fraction_bits);
    out.mid = {round_div(sum2.x, denominator), round_div(sum2.y, denominator),
               round_div(sum2.z, denominator)};
    constexpr i64 mask = (i64{1} << spin_fraction_bits) - 1;
    out.spin = {static_cast<std::int32_t>(w.x >> spin_fraction_bits),
                static_cast<std::int32_t>(w.y >> spin_fraction_bits),
                static_cast<std::int32_t>(w.z >> spin_fraction_bits)};
    out.fraction = {static_cast<std::int32_t>(w.x & mask), static_cast<std::int32_t>(w.y & mask),
                    static_cast<std::int32_t>(w.z & mask)};
    out.done = true;
    return out;
}

mat rotated_by(const mat& m, const vec64& turn) {
    if (turn.x == 0 && turn.y == 0 && turn.z == 0)
        return m;
    const i64 len = length(turn);
    const auto a = static_cast<angle>(static_cast<std::uint64_t>(len));
    const vec u = unit30(turn);
    const i64 c = cos30(a), s = sin30(a), oc = i64{one} - c;
    const auto q = [&](i64 p, i64 r) { return mul30(oc, mul30(p, r)); };
    const auto narrow = [](i64 v) { return static_cast<std::int32_t>(v); };
    const mat r{narrow(c + q(u.x, u.x)),
                narrow(q(u.x, u.y) - mul30(s, u.z)),
                narrow(q(u.x, u.z) + mul30(s, u.y)),
                narrow(q(u.y, u.x) + mul30(s, u.z)),
                narrow(c + q(u.y, u.y)),
                narrow(q(u.y, u.z) - mul30(s, u.x)),
                narrow(q(u.z, u.x) - mul30(s, u.y)),
                narrow(q(u.z, u.y) + mul30(s, u.x)),
                narrow(c + q(u.z, u.z))};
    return multiply(m, r);
}

} // namespace starspeed::games::combat::wide
