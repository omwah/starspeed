#include "games/wide/combat/wide_world.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

/// Gravity in the wide world, in whole numbers.
///
/// The pull of a body of mass `m` on another at a distance `r` (fine units, 256 to a unit) is
/// worked out in 2^-16 of a fine unit a frame, each frame ("sub units"):
/// `a = G * m * 2^40 / (1000 * r^2)` for `G` the pack's `gravity_constant` (thousandths), `m` in
/// mass units. (In units, `G m / (1000 r_units^2)`; a unit is 2^8 fine units and a fine unit 2^16
/// sub units, and `r_units^2` is `r^2 / 2^16`: the factor is 2^(8 + 16 + 16) = 2^40.) Inside the
/// body's own radius `R` the pull is that at `R` times `r / R`.
///
/// Bounds: `G` is at most 10^6 (below 2^20) and a mass below 2^31, so `G * m` is below 2^51. A
/// distance between two places held in the world (1.5 * 2^30 fine units either side, three axes)
/// is below 2^34, so `1000 * r` is below 2^44. `G * m * 2^40` (below 2^91) is multiplied and
/// divided by `mul_div` in 128 bits; its quotient by `1000 * r` is cut at 2^64 - 1, which only a
/// distance below 2^17 can reach (`G * m * 2^40 / (1000 * r) >= 2^64` needs `r <= G * m / 2^34`),
/// and the quotient by `r` is then at least 2^47, far above `pull_cap` (2^32 sub units, 65536 fine
/// units a frame a frame), so a cut quotient is held to the cap as the true value would be. The
/// components of a pull are the unit vector's (Q30, at most 2^30) times the pull over 2^30, below
/// 2^32 each (the product is below 2^62, worked out in 64 bits by `mul_shr30`); at most 80 pulls
/// are added (16 bodies of scenery and 64 of the table): below 2^39 in a signed 64-bit number. The
/// part of the velocity below a fine unit is kept in the same unit
/// (`drift_frac`, 0 to 65535); what rounds off is whole fine units a frame, added to the drift
/// held to what 32 bits take. With `gravity_through_thrust` what the pulls add is also summed in
/// `body::fall`, which the frame's thrust cancelling and decays do not take off.
namespace starspeed::games::combat::wide {

namespace {

constexpr int fine_shift = 8;

vec64 minus(const vec& a, const vec& b) {
    return {static_cast<std::int64_t>(a.x) - b.x, static_cast<std::int64_t>(a.y) - b.y,
            static_cast<std::int64_t>(a.z) - b.z};
}

using i64 = std::int64_t;
using u64 = std::uint64_t;

constexpr u64 pull_cap = u64{1} << 32;

/// The pull, in sub units, of `m` at distance `r`, outside a body of radius `radius` (fine units).
u64 pull_of(u64 g_times_mass, u64 r, u64 radius) {
    const u64 at = std::max(r, radius);
    const u64 scaled = mul_div(g_times_mass, u64{1} << 40, 1000 * at);
    const u64 outside = std::min(scaled / at, pull_cap);
    return r >= radius ? outside : mul_div(outside, r, radius);
}

/// A 128-bit unsigned number, for the pull of a body of the sky: its mass times a power of two is
/// beyond 64 bits.
struct u128 {
    u64 hi = 0, lo = 0;
};

u128 product_of(u64 a, u64 b) {
    constexpr u64 low = 0xFFFFFFFFull;
    const u64 a0 = a & low, a1 = a >> 32, b0 = b & low, b1 = b >> 32;
    const u64 p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    const u64 mid = (p00 >> 32) + (p01 & low) + (p10 & low);
    return {p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32), (p00 & low) | (mid << 32)};
}

/// `v` times a small `k` (below 2^16), or false where it passes 128 bits.
bool times_small(u128& v, u64 k) {
    const u128 low = product_of(v.lo, k), high = product_of(v.hi, k);
    const u64 top = low.hi + high.lo;
    if (high.hi != 0 || top < low.hi)
        return false;
    v = {top, low.lo};
    return true;
}

int bits_of(u128 v) {
    int n = 0;
    for (u64 part = v.hi != 0 ? v.hi : v.lo; part != 0; part >>= 1)
        ++n;
    return n + (v.hi != 0 ? 64 : 0);
}

u128 shifted_left(u128 v, int by) {
    if (by == 0)
        return v;
    if (by >= 64)
        return {v.lo << (by - 64), 0};
    return {(v.hi << by) | (v.lo >> (64 - by)), v.lo << by};
}

bool at_least(const u128& a, const u128& b) {
    return a.hi != b.hi ? a.hi > b.hi : a.lo >= b.lo;
}

u128 minus_of(const u128& a, const u128& b) {
    return {a.hi - b.hi - (a.lo < b.lo ? 1 : 0), a.lo - b.lo};
}

/// `n / d` rounded down, held to `cap`; `d` is below 2^127.
u64 quotient_of(const u128& n, const u128& d, u64 cap) {
    u128 rest;
    u64 q_hi = 0, q_lo = 0;
    for (int i = 127; i >= 0; --i) {
        const u64 bit = i >= 64 ? (n.hi >> (i - 64)) & 1 : (n.lo >> i) & 1;
        rest = {(rest.hi << 1) | (rest.lo >> 63), (rest.lo << 1) | bit};
        if (at_least(rest, d)) {
            rest = minus_of(rest, d);
            (i >= 64 ? q_hi : q_lo) |= u64{1} << (i & 63);
        }
    }
    return q_hi != 0 ? cap : std::min(q_lo, cap);
}

/// The pull of a body of the sky of mass `mass * 2^shift`, in sub units: the same law as `pull_of`,
/// `G * M * 2^40 / (1000 * at^2)` for the distance `at` (fine units, the larger of the distance and
/// the radius) in one division in 128 bits, so that it rounds as `pull_of` does.
///
/// Bounds: `G` below 2^20 and `mass` at most 2^48 make `G * mass` at most 2^68; times 2^(40 +
/// `shift`) with `shift` at most 24 it is below 2^132, which a sum of the bounds can pass: a number
/// that passes 128 bits is held to the cap, as the true pull of it is (a mass so large that its
/// pull at the least distance a body of the sky can have, its own radius, is far past the cap).
/// `at` is at most 2^49 fine units (2^40 units a side, three sides, and the eye's offset): `at^2`
/// is below 2^98 and `1000 * at^2` below 2^108.
u64 sky_pull_of(u64 g, u64 mass, int shift, u64 distance, u64 radius) {
    const u64 at = std::max(distance, radius);
    u128 n = product_of(g, mass);
    if (n.hi == 0 && n.lo == 0)
        return 0;
    if (bits_of(n) + 40 + shift > 128)
        return distance >= radius ? pull_cap : mul_div(pull_cap, distance, radius);
    n = shifted_left(n, 40 + shift);
    u128 d = product_of(at, at);
    if (!times_small(d, 1000))
        return 0; // (cannot be: `at` is below 2^49)
    const u64 outside = quotient_of(n, d, pull_cap);
    return distance >= radius ? outside : mul_div(outside, distance, radius);
}

} // namespace

/// Whether the body is pulled: a ship (the player's too), a craft or a shot, as the pack says, and
/// not one that is being destroyed.
bool wide_world::feels_gravity(const body& o) const {
    if (o.state() == 0 || (o.owner & 0x80))
        return false;
    switch (o.category) {
    case 5:
    case 6:
        return (numbers_.gravity_feel & 1) != 0;
    case 3:
    case 4:
        return (numbers_.gravity_feel & 2) != 0;
    case 1:
    case 2:
        return (numbers_.gravity_feel & 4) != 0;
    default:
        return false;
    }
}

/// Each body that feels gravity has its velocity changed for the frame by the pull of the bodies
/// of scenery that have a mass and, with `gravity_between`, of the other bodies that feel it. The
/// pulls are worked out from the places at the start of the frame, in the order of the table, so
/// that the result does not depend on the order the bodies are visited in; the two bodies of a pair
/// take their directions from the same vector and so are pulled by exactly opposite directions.
void wide_world::pull_by_gravity() {
    const u64 g = static_cast<u64>(numbers_.gravity_constant);
    const i64 reach = static_cast<i64>(numbers_.gravity_reach) << fine_shift;
    pulls_.clear();
    for (int i = 0; i < count; ++i) {
        const auto& o = bodies[static_cast<std::size_t>(i)];
        if (o.state() == 0)
            continue;
        const bool scenery = o.category == 8 && o.mass > 0;
        if (scenery || (numbers_.gravity_between != 0 && feels_gravity(o)))
            pulls_.push_back(i);
    }
    if (pulls_.empty() && sky_.empty())
        return;
    for (int i = 0; i < count; ++i) {
        auto& o = bodies[static_cast<std::size_t>(i)];
        if (!feels_gravity(o) || (i == 0 && ship_is_ported()))
            continue;
        vec64 sum = pull_by_sky(o);
        for (const int s : pulls_) {
            if (s == i)
                continue;
            const auto& from = bodies[static_cast<std::size_t>(s)];
            const vec64 d = minus(from.at, o.at);
            const u64 ax = static_cast<u64>(d.x < 0 ? -d.x : d.x);
            const u64 ay = static_cast<u64>(d.y < 0 ? -d.y : d.y);
            const u64 az = static_cast<u64>(d.z < 0 ? -d.z : d.z);
            const i64 r = length({static_cast<i64>(ax), static_cast<i64>(ay), static_cast<i64>(az)});
            if (r == 0 || (reach > 0 && r > reach))
                continue;
            const u64 mass = from.category == 8 ? static_cast<u64>(from.mass)
                                                : static_cast<u64>(mass_of(s));
            const u64 radius = static_cast<u64>(std::max(from.radius, 1)) << fine_shift;
            const u64 pull = pull_of(g * mass, static_cast<u64>(r), radius);
            if (pull == 0)
                continue;
            // (The direction from the sizes alone, then the signs: the pair's two ends are exact
            // opposites.)
            const vec n = unit30({static_cast<i64>(ax), static_cast<i64>(ay), static_cast<i64>(az)});
            sum.x += (d.x < 0 ? -1 : 1) * static_cast<i64>(mul_shr30(static_cast<u64>(n.x), pull));
            sum.y += (d.y < 0 ? -1 : 1) * static_cast<i64>(mul_shr30(static_cast<u64>(n.y), pull));
            sum.z += (d.z < 0 ? -1 : 1) * static_cast<i64>(mul_shr30(static_cast<u64>(n.z), pull));
        }
        const bool keep = numbers_.gravity_through_thrust != 0;
        const auto apply = [keep](std::int32_t& velocity, std::int32_t& part, std::int32_t& fall,
                                  i64 pull) {
            const i64 total = static_cast<i64>(part) + pull;
            part = static_cast<std::int32_t>(total & 0xFFFF); // (floor: the part stays 0..65535)
            const i64 moved = static_cast<i64>(velocity) + (total >> 16);
            const i64 now = std::clamp<i64>(moved, std::numeric_limits<std::int32_t>::min(),
                                            std::numeric_limits<std::int32_t>::max());
            if (keep)
                fall = static_cast<std::int32_t>(
                    std::clamp<i64>(static_cast<i64>(fall) + (now - velocity),
                                    std::numeric_limits<std::int32_t>::min(),
                                    std::numeric_limits<std::int32_t>::max()));
            velocity = static_cast<std::int32_t>(now);
        };
        apply(o.drift.x, o.drift_frac.x, o.fall.x, sum.x);
        apply(o.drift.y, o.drift_frac.y, o.fall.y, sum.y);
        apply(o.drift.z, o.drift_frac.z, o.fall.z, sum.z);
    }
}

/// What the bodies of the sky that have a mass add to the pull on `o` in a frame (sub units), from
/// where they truly are: each by the law of the scenery's pull, its direction from the sizes alone.
/// Each part is below 2^32 and at most 8 bodies are added.
vec64 wide_world::pull_by_sky(const body& o) const {
    vec64 sum;
    const u64 g = static_cast<u64>(numbers_.gravity_constant);
    const i64 reach = static_cast<i64>(numbers_.gravity_reach) << fine_shift;
    for (const auto& s : sky_) {
        if (s.mass == 0)
            continue;
        const vec64 d{(i64{s.at[0]} << fine_shift) - o.at.x, (i64{s.at[1]} << fine_shift) - o.at.y,
                      (i64{s.at[2]} << fine_shift) - o.at.z};
        const u64 ax = static_cast<u64>(d.x < 0 ? -d.x : d.x);
        const u64 ay = static_cast<u64>(d.y < 0 ? -d.y : d.y);
        const u64 az = static_cast<u64>(d.z < 0 ? -d.z : d.z);
        const i64 r = length({static_cast<i64>(ax), static_cast<i64>(ay), static_cast<i64>(az)});
        if (r == 0 || (reach > 0 && r > reach))
            continue;
        const u64 pull = sky_pull_of(g, s.mass, s.mass_shift, static_cast<u64>(r),
                                     static_cast<u64>(s.radius) << fine_shift);
        if (pull == 0)
            continue;
        const vec n = unit30({static_cast<i64>(ax), static_cast<i64>(ay), static_cast<i64>(az)});
        sum.x += (d.x < 0 ? -1 : 1) * static_cast<i64>(mul_shr30(static_cast<u64>(n.x), pull));
        sum.y += (d.y < 0 ? -1 : 1) * static_cast<i64>(mul_shr30(static_cast<u64>(n.y), pull));
        sum.z += (d.z < 0 ? -1 : 1) * static_cast<i64>(mul_shr30(static_cast<u64>(n.z), pull));
    }
    return sum;
}

} // namespace starspeed::games::combat::wide
