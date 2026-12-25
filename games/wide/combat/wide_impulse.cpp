#include "games/wide/combat/wide_world.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

/// What shots, blasts and firing do to the bodies' motion in the wide world: a bolt that strikes
/// gives the body its momentum at the place it struck, a blast pushes the bodies near it away, and
/// a shooter takes back the momentum of what it fired. All of it is off with the pack's numbers
/// at 0 (the default). Whole numbers only.
namespace starspeed::games::combat::wide {

/// (Defined in `wide_world.cpp`: the body as a bump sees it.)
motion motion_of(const body& o, const shape& s, std::int32_t mass, std::int32_t fine_per_speed);

namespace {

using i32 = std::int32_t;
using i64 = std::int64_t;

i32 narrow(i64 v) {
    return static_cast<i32>(
        std::clamp<i64>(v, std::numeric_limits<i32>::min(), std::numeric_limits<i32>::max()));
}

/// Masses of shots are given in thousandths of a mass unit.
constexpr i64 milli = 1000;

/// `a * b / d` rounded to the nearest whole number, halves away from zero (`d` above 0).
i64 scaled(i64 a, i64 b, i64 d) {
    const i64 n = a * b;
    return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

} // namespace

/// Gives the body at `index` the impulse `impulse` (mass times fine units a frame, world axes) at
/// `point`: its drift changes by the impulse over its mass and its spin by the impulse's moment
/// (as a bump's spin, held to the same cap). Only ships, craft and the player's ship take it.
void wide_world::push_body(int index, const vec& point, const vec64& impulse) {
    // (A ship that a port has is not moved by shots, blasts or recoil.)
    if (index < 0 || index >= count || index == 1 || (index == 0 && ship_is_ported()))
        return;
    auto& b = bodies[static_cast<std::size_t>(index)];
    if (b.state() == 0 || (b.owner & 0x80) != 0 ||
        (index != 0 && b.category != 3 && b.category != 5 && b.category != 6))
        return;
    const auto n = contact_numbers_of();
    const auto m = motion_of(b, shape_of_body(index), mass_of(index), to_fine_speed(1));
    const auto e = impulse_on(m, point, impulse, n);
    b.drift = {narrow(static_cast<i64>(b.drift.x) + e.dv.x),
               narrow(static_cast<i64>(b.drift.y) + e.dv.y),
               narrow(static_cast<i64>(b.drift.z) + e.dv.z)};
    const i64 cap = static_cast<i64>(n.spin_cap);
    const auto spun = [&](i32 v, i32 d) { return narrow(std::clamp<i64>(i64{v} + d, -cap, cap)); };
    b.spin = {spun(b.spin.x, e.dspin.x), spun(b.spin.y, e.dspin.y), spun(b.spin.z, e.dspin.z)};
}

/// The mass of a shot (a bolt) or of a launched craft in the pack's thousandths of a mass unit (0:
/// it has none). A craft weighs what the launch gave its body (`missile_mass`, whole units), the
/// mass a bump and a blast use too.
std::int64_t wide_world::shot_mass_milli(const body& shot) const {
    if (shot.category == 1)
        return shot.shot_mass > 0 ? shot.shot_mass : numbers_.bolt_mass;
    return shot.mass > 0 ? static_cast<std::int64_t>(shot.mass) * milli : numbers_.missile_mass;
}

/// The shot at `shot` has struck the body `target` at the place `from` + (`to` - `from`) * `t` /
/// 65536. The two stick for the moment of the strike (the shot is gone or tumbles away): the body
/// takes `mu * v` of momentum, `mu` the reduced mass of shot and body and `v` the shot's velocity
/// against the body's, so that what the body gains the shot loses. The impulse acts at the place
/// of the strike.
void wide_world::shot_strikes(int shot, int target, const vec& from, const vec& to,
                              std::uint32_t t) {
    const auto& s = bodies[static_cast<std::size_t>(shot)];
    const i64 mass_s = shot_mass_milli(s);
    if (mass_s <= 0)
        return;
    const auto& o = bodies[static_cast<std::size_t>(target)];
    const vec vs = velocity_of(s), vo = velocity_of(o);
    const i64 mass_o = static_cast<i64>(mass_of(target)) * milli;
    const i64 mu_milli = scaled(mass_s, mass_o, mass_s + mass_o);
    const auto share = [&](i64 c) { return scaled(mu_milli, c, milli); };
    const vec64 impulse{share(static_cast<i64>(vs.x) - vo.x), share(static_cast<i64>(vs.y) - vo.y),
                        share(static_cast<i64>(vs.z) - vo.z)};
    const auto along = [&](i32 a, i32 b) {
        return narrow(i64{a} + (i64{b} - a) * static_cast<i64>(t) / 65536);
    };
    push_body(target, {along(from.x, to.x), along(from.y, to.y), along(from.z, to.z)}, impulse);
}

/// A blow of `damage` points that struck the player's ship at `at` and carried no momentum: the
/// ship takes `hit_nudge` thousandths of a speed unit for each point, along `heading`, at the place
/// it struck (so that a blow off the middle turns it a little).
void wide_world::nudge_player(int damage, const vec& at,
                              const std::array<std::int32_t, 3>& heading) {
    const i64 whole =
        scaled(mass_of(0), static_cast<i64>(numbers_.hit_nudge) * damage * to_fine_speed(1), milli);
    push_body(0, at,
              {mul30(whole, heading[0]), mul30(whole, heading[1]), mul30(whole, heading[2])});
}

/// The shooter at `index` has made the shot `shot` (at its muzzle): it takes `recoil_fraction` per
/// mille of the shot's momentum in its own frame, the other way, at the muzzle. That is the nose
/// times the muzzle speed plus the push of a craft pushed out of its bay (its drift less the
/// shooter's velocity where it took that): all the shooter gave the shot; what it carries of the
/// shooter's velocity is the shooter's already.
void wide_world::recoil_from(int index, int shot) {
    if (numbers_.recoil_fraction <= 0)
        return;
    const auto& s = bodies[static_cast<std::size_t>(shot)];
    const i64 mass_s = shot_mass_milli(s);
    if (mass_s <= 0)
        return;
    const i64 muzzle = static_cast<i64>(s.speed) * to_fine_speed(1);
    std::array<i64, 3> pushed{};
    if (s.eject > 0) {
        const vec carried = numbers_.shots_inherit_velocity != 0
                                ? velocity_of(bodies[static_cast<std::size_t>(index)])
                                : vec{};
        pushed = {static_cast<i64>(s.drift.x) - carried.x, static_cast<i64>(s.drift.y) - carried.y,
                  static_cast<i64>(s.drift.z) - carried.z};
    }
    const auto back = [&](std::int32_t nose, i64 push) {
        // The nose is Q30: the impulse is mass (in thousandths) times per mille times the speed
        // along the axis.
        const i64 along = scaled(muzzle, nose, i64{1} << 30) + push;
        return -scaled(along, mass_s * numbers_.recoil_fraction, milli * milli);
    };
    // (Where the pack says so, a launched craft's guns do not turn it: the recoil acts through its
    // centre of mass.)
    vec point = s.at;
    if (numbers_.craft_recoil_centre != 0 && index >= 2) {
        const auto& shooter = bodies[static_cast<std::size_t>(index)];
        if (shooter.category == 3) {
            const vec mass_at = shape_of_body(index).centre_of_mass;
            const vec64 c = rotate(shooter.facing, vec64{mass_at.x, mass_at.y, mass_at.z});
            point = {narrow(static_cast<i64>(shooter.at.x) + c.x),
                     narrow(static_cast<i64>(shooter.at.y) + c.y),
                     narrow(static_cast<i64>(shooter.at.z) + c.z)};
        }
    }
    push_body(
        index, point,
        {back(s.facing[1], pushed[0]), back(s.facing[4], pushed[1]), back(s.facing[7], pushed[2])});
}

/// The blast of the body at `victim`, which is being destroyed: every ship, craft and the player's
/// ship within `blast_radius` units is pushed away from its middle by an impulse of `blast_impulse`
/// thousandths of a speed unit times the victim's mass at the middle, falling in proportion to the
/// distance to nothing at the radius. The impulse acts at the middle of the body's box nearest the
/// blast (so a blast beside a ship turns it as well as pushing it).
void wide_world::blast_from(int victim) {
    if (numbers_.blast_impulse <= 0 || numbers_.blast_radius <= 0)
        return;
    const vec centre = bodies[static_cast<std::size_t>(victim)].at;
    const i64 radius = static_cast<i64>(numbers_.blast_radius) * 256;
    // At the middle, in mass times fine units a frame (the pack's number is in thousandths).
    const i64 whole =
        scaled(mass_of(victim), static_cast<i64>(numbers_.blast_impulse) * to_fine_speed(1), milli);
    for (int i = 0; i < count; ++i) {
        if (i == victim || i == 1)
            continue;
        const auto& o = bodies[static_cast<std::size_t>(i)];
        if (o.state() == 0 || (o.owner & 0x80) != 0 ||
            (i != 0 && o.category != 3 && o.category != 5 && o.category != 6))
            continue;
        // The middle of the nearest box (the body's origin where it has none).
        vec64 best{o.at.x, o.at.y, o.at.z};
        i64 best_gap = std::numeric_limits<i64>::max();
        for (const auto& bx : shape_of_body(i).boxes) {
            const vec64 r = rotate(o.facing, {bx.centre.x, bx.centre.y, bx.centre.z});
            const vec64 w{o.at.x + r.x, o.at.y + r.y, o.at.z + r.z};
            const i64 gap = length({w.x - centre.x, w.y - centre.y, w.z - centre.z});
            if (gap < best_gap)
                best = w, best_gap = gap;
        }
        const vec64 away{best.x - centre.x, best.y - centre.y, best.z - centre.z};
        const i64 gap = length(away);
        if (gap >= radius)
            continue;
        // (A blast at a body's very middle pushes it up: a direction it has to have.)
        const vec dir = gap > 0 ? unit30(away) : vec{0, 0, one};
        i64 size = scaled(whole, radius - gap, radius);
        if (numbers_.blast_by_size != 0) {
            // (A body takes of the blast by the area it shows it: no body more than the whole.)
            const i64 own = std::max(o.radius, 0);
            const i64 players = std::max(env_.numbers.player_radius, 1);
            if (own < players)
                size = scaled(size, own * own, players * players);
        }
        push_body(i, {narrow(best.x), narrow(best.y), narrow(best.z)},
                  {mul30(size, dir.x), mul30(size, dir.y), mul30(size, dir.z)});
    }
}

} // namespace starspeed::games::combat::wide
