#include "games/common/combat/wide/wide_world.h"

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
    if (pulls_.empty())
        return;
    for (int i = 0; i < count; ++i) {
        auto& o = bodies[static_cast<std::size_t>(i)];
        if (!feels_gravity(o))
            continue;
        vec64 sum;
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

} // namespace starspeed::games::combat::wide
