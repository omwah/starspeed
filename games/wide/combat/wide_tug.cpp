#include "games/wide/combat/wide_world.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

/// The player's ship held by its fighter's mind while the player flies a fighter
/// (`wingman_tug_look`), in whole numbers. It has what the player has and no more: the throttle,
/// the flight assist, the maneuvering thrusters and a turn no faster than the ship's own. Each
/// frame, before the frame's moving, it does the first of these that applies:
///
///  1. a ship (or a body of scenery) would run into the ship within `wingman_tug_look` frames:
///     it turns to the side out of its way and goes there as fast as the ship goes;
///  2. bolts have been coming near: it weaves, in a loop round the place it was left laid across
///     the line they come on;
///  3. it is farther than `wingman_tug_home` from that place: it flies back to it;
///  4. else it holds still.
namespace starspeed::games::combat::wide {

namespace {

using i32 = std::int32_t;
using i64 = std::int64_t;

constexpr int fine_shift = 8;
/// 16-bit angle units to radians, in Q30 (2 pi / 65536).
constexpr i64 radians_of_angle = 102944;
/// The part of a unit vector (Q30) above which a thruster of that axis is worked (a quarter).
constexpr i64 thruster_least = i64{1} << 28;
vec64 widen(const vec& v) {
    return {v.x, v.y, v.z};
}

vec64 minus(const vec& a, const vec& b) {
    return {static_cast<i64>(a.x) - b.x, static_cast<i64>(a.y) - b.y, static_cast<i64>(a.z) - b.z};
}

vec64 sum(const vec64& a, const vec64& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

vec64 times(const vec64& v, i64 n) {
    return {v.x * n, v.y * n, v.z * n};
}

i64 dot(const vec64& a, const vec64& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

/// How much of `v` is along the unit vector `u` (Q30).
i64 along(const vec64& v, const vec& u) {
    return mul30(v.x, u.x) + mul30(v.y, u.y) + mul30(v.z, u.z);
}

/// The part of `v` across the unit vector `u` (Q30).
vec64 across(const vec64& v, const vec& u) {
    const i64 a = along(v, u);
    return {v.x - mul30(a, u.x), v.y - mul30(a, u.y), v.z - mul30(a, u.z)};
}

/// `s` (Q30) of the unit vector `u`.
vec64 share(i64 s, const vec& u) {
    return {mul30(s, u.x), mul30(s, u.y), mul30(s, u.z)};
}

/// A place held within what the world and the contact library take.
vec place_of(const vec64& v) {
    constexpr i64 reach = (i64{1} << 30) + (i64{1} << 29);
    return {static_cast<i32>(std::clamp(v.x, -reach, reach)),
            static_cast<i32>(std::clamp(v.y, -reach, reach)),
            static_cast<i32>(std::clamp(v.z, -reach, reach))};
}

vec axis_of(const mat& m, std::size_t column) {
    return {m[column], m[3 + column], m[6 + column]};
}

/// A part of a unit vector (Q30) big enough to have a direction (an eighth).
bool leans(const vec64& v) {
    return length(v) > (i64{1} << 27);
}

/// Where a thing at `d` (fine units) with the velocity `v` against the ship is nearest it within
/// `frames` frames: when, and its offset then. False when it is not coming nearer.
struct nearest_pass {
    i64 when = 0;
    vec64 offset;
};
bool pass_of(const vec64& d, const vec64& v, i64 frames, nearest_pass& out) {
    const i64 closing = -dot(d, v), pace = dot(v, v);
    if (closing <= 0 || pace <= 0)
        return false;
    out.when = std::min(closing / pace, frames);
    out.offset = sum(d, times(v, out.when));
    return true;
}

} // namespace

std::int32_t wide_world::tug_draw(std::int32_t most) {
    tug_.draws = tug_.draws * 1103515245u + 12345u;
    return static_cast<i32>((tug_.draws >> 16) % static_cast<std::uint32_t>(2 * most + 1)) - most;
}

bool wide_world::wingman_may_hold_tug() const {
    if (numbers_.wingman_tug_look <= 0 || held || over || ship_is_ported() || !thrust_flown() ||
        viewpoint < 2 || viewpoint >= count)
        return false;
    // (A ship whose engines give nothing cannot be flown.)
    if (bodies[0].top_speed <= 0 || thrust_of_player() <= 0)
        return false;
    const auto& craft = bodies[static_cast<std::size_t>(viewpoint)];
    return craft.state() != 0 && craft.owner == 1 && craft.category == 3 &&
           craft.launch_type >= 0 && craft.weapons != 0;
}

void wide_world::wingman_leave_tug() {
    // (The place the ship was left is kept until the player has the ship's own view again: a mind
    // or a drive that fails for a while takes up the same place when it works again.)
    if (viewpoint == 0)
        tug_.placed = false;
    if (!tug_.active)
        return;
    // (What it had asked of the ship and its engines is not carried on after it: no turn still to
    // do, no thruster eased in and no speed of a thruster still fading. The throttle, the assist
    // and the thrusters' orders are the caller's, set anew each frame. The player's own turn is
    // not in `want_yaw` (it is the pilot's `asked_` of the viewpoint), so the player who has the
    // ship back is not left turning the way the Wingman was: at the speed of The Long Ebb as
    // shipped the ship is nearly always still turning when the pilot returns.)
    bodies[0].want_yaw = bodies[0].want_pitch = 0;
    for (auto& level : thruster_level_)
        level = 0;
    burst_ = {};
    spool_level_ = 0;
    const auto was = tug_;
    tug_ = {};
    tug_.draws = was.draws;
    tug_.placed = was.placed;
    tug_.home = was.home;
}

/// The ship or body of scenery it is to get out of the way of: the heaviest and soonest of those
/// that would come too near, with where it will pass (`offset`, from the ship), the line it comes
/// on and the room wanted. -1: none.
int wide_world::tug_danger(vec64& offset, vec& line, std::int64_t& need) const {
    const auto& ship = bodies[0];
    const vec ours = velocity_of(ship);
    const i64 frames = numbers_.wingman_tug_look;
    const i64 spare = static_cast<i64>(numbers_.wingman_tug_room) << fine_shift;
    int found = -1;
    i64 most = -1;
    for (int i = 2; i < count; ++i) {
        const auto& o = bodies[static_cast<std::size_t>(i)];
        const bool scenery = o.category == 8 && o.kind == 1;
        const bool other = o.state() != 0 && !(o.owner & 0x80) && o.owner != 1 &&
                           (o.category == 3 || o.category == 5 || o.category == 6);
        if (!scenery && !other)
            continue;
        const vec theirs = scenery ? vec{} : velocity_of(o);
        i64 room = ((static_cast<i64>(o.radius) + ship.radius) << fine_shift) + spare;
        nearest_pass pass;
        bool comes = false;
        const auto extra = scenery ? extras_.find(i) : extras_.end();
        if (extra != extras_.end() && extra->second.hull) {
            // A body with hull boxes (a station) is met by its boxes, not by its sphere, at places
            // along the ship's way.
            if (dot(minus(o.at, ship.at), widen(ours)) <= 0)
                continue;
            const pose there{o.at, o.facing};
            for (i64 k = 1; k <= 8 && !comes; ++k) {
                const i64 when = frames * k / 8;
                const pose mine{place_of(sum(widen(ship.at), times(widen(ours), when))),
                                ship.facing};
                if (is_near(shape_of_body(0), mine, *extra->second.hull, there, spare)) {
                    comes = true;
                    pass.when = when;
                    pass.offset = minus(o.at, mine.at);
                    room = length(pass.offset) * 2;
                }
            }
        } else {
            const vec64 d = minus(o.at, ship.at);
            comes = pass_of(d, minus(theirs, ours), frames, pass) && length(pass.offset) < room;
            // (The one it is clearing is still in the way while it would come to where the ship is
            // now: else the ship would brake into its path the moment it had room.)
            nearest_pass still;
            if (!comes && i == tug_.threat && pass_of(d, widen(theirs), frames, still) &&
                length(still.offset) < room) {
                comes = true;
                pass = still;
            }
        }
        if (!comes)
            continue;
        // (A heavy one counts for more than a light one, and a near pass for more than a far one.)
        const i64 weight = scenery ? 0xFFFF : mass_of(i);
        i64 worth = weight * 1024 / (pass.when + 16);
        if (i == tug_.threat)
            worth += worth / 4;
        if (worth > most) {
            most = worth;
            found = i;
            offset = pass.offset;
            line = unit30(scenery ? widen(ours) : minus(theirs, ours));
            need = room;
        }
    }
    return found;
}

/// Whether a bolt is coming near the ship, and the way the soonest of them comes from (a unit
/// vector toward it).
bool wide_world::tug_under_fire(vec& from) const {
    if (numbers_.wingman_tug_near <= 0)
        return false;
    const auto& ship = bodies[0];
    const vec ours = velocity_of(ship);
    const i64 room = (static_cast<i64>(ship.radius) + numbers_.wingman_tug_near) << fine_shift;
    i64 soonest = -1;
    for (int i = 2; i < count; ++i) {
        const auto& o = bodies[static_cast<std::size_t>(i)];
        if (o.state() == 0 || o.category != 1 || (o.owner & 0x80) || o.owner < 2)
            continue;
        const vec64 relative = minus(velocity_of(o), ours);
        nearest_pass pass;
        if (!pass_of(minus(o.at, ship.at), relative, std::max(o.timer, 0), pass) ||
            length(pass.offset) >= room)
            continue;
        if (soonest < 0 || pass.when < soonest) {
            soonest = pass.when;
            from = unit30({-relative.x, -relative.y, -relative.z});
        }
    }
    return soonest >= 0;
}

bool wide_world::wingman_hold_tug() {
    if (!wingman_may_hold_tug()) {
        wingman_leave_tug();
        return false;
    }
    auto& t = tug_;
    auto& ship = bodies[0];
    t.active = true;
    if (!t.placed) {
        t.placed = true;
        t.home = ship.at;
    }
    const vec right = axis_of(ship.facing, 0), nose = axis_of(ship.facing, 1),
              up = axis_of(ship.facing, 2);
    const vec64 to_home = minus(t.home, ship.at);
    const i64 home_away = length(to_home) >> fine_shift;
    const i64 home_room = numbers_.wingman_tug_home;

    // What is in the way, and for how long it has seen something there.
    vec64 offset;
    vec line;
    i64 need = 0;
    const int threat = tug_danger(offset, line, need);
    if (threat < 0) {
        t.threat = -1;
        t.seen = 0;
    } else {
        // The way out: across the line it comes on, to the side away from where it will pass. One
        // that comes dead at the ship has no side: it goes the way its nose is already on.
        const vec64 miss = across(offset, line);
        const bool dead_on = length(miss) < need / 4;
        // (It keeps to the way it chose, unless the other has changed its own so that this now
        // goes toward where it will pass.)
        const bool turned_about = !dead_on && length(miss) > need / 2 && along(miss, t.away) > 0;
        if (threat != t.threat || turned_about) {
            t.threat = threat;
            vec64 side{-miss.x, -miss.y, -miss.z};
            if (dead_on) {
                side = across(widen(nose), line);
                if (!leans(side))
                    side = across(widen(unit30(to_home)), line);
                if (!leans(side))
                    side = across(widen(right), line);
            }
            vec way = unit30(side);
            // (It is not exact: the way is off by up to `wingman_tug_error` to a side and up.)
            if (numbers_.wingman_tug_error > 0) {
                const i64 a = tug_draw(numbers_.wingman_tug_error) * radians_of_angle;
                const i64 b = tug_draw(numbers_.wingman_tug_error) * radians_of_angle;
                way = unit30(sum(widen(way), sum(share(a, right), share(b, up))));
            }
            t.away = way;
        }
        t.seen = std::min(t.seen + 1, 0x7FFF);
    }

    // Whether it is being shot at, and for how long.
    vec from;
    if (tug_under_fire(from)) {
        t.fire_from = from;
        t.under_fire = std::max(1, numbers_.wingman_tug_weave_frames);
    } else if (t.under_fire > 0)
        --t.under_fire;
    t.alerted = t.under_fire > 0 ? std::min(t.alerted + 1, 0x7FFF) : 0;

    const i64 top = ship.top_speed;
    const i64 pace =
        numbers_.wingman_tug_speed > 0 ? std::min<i64>(numbers_.wingman_tug_speed, top) : top;
    vec way;       // the way it wants to go (a unit vector; nothing: it holds still)
    i64 speed = 0; // and how fast
    bool thrusters = false;
    if (t.threat >= 0 && t.seen > numbers_.wingman_tug_react) {
        way = t.away;
        speed = top; // (out of the way as fast as the ship goes)
        thrusters = true;
        t.returning = false;
    } else if (t.alerted > numbers_.wingman_tug_react) {
        // Weaving: a loop round the place it was left, laid across the line the bolts come on, so
        // that it keeps its speed across that line and goes nowhere.
        const vec64 f = widen(t.fire_from);
        const i64 radius = std::max(1, numbers_.wingman_tug_loop);
        // Out from the middle of the loop (at the middle: the way the nose is on).
        const vec64 out = across({-to_home.x, -to_home.y, -to_home.z}, t.fire_from);
        const i64 far = length(out) >> fine_shift;
        vec64 side = out;
        if (far < radius / 8)
            side = across(widen(nose), t.fire_from);
        if (far < radius / 8 && !leans(side))
            side = across(widen(right), t.fire_from);
        const vec r = unit30(side);
        vec round = unit30({mul30(f.y, r.z) - mul30(f.z, r.y), mul30(f.z, r.x) - mul30(f.x, r.z),
                            mul30(f.x, r.y) - mul30(f.y, r.x)});
        // (Round it the way it is already going.)
        const vec velocity = velocity_of(ship);
        if (dot({velocity.x, velocity.y, velocity.z},
                {round.x >> 15, round.y >> 15, round.z >> 15}) < 0)
            round = {-round.x, -round.y, -round.z};
        // In or out toward the loop's size, and along the line of fire back to the place's level.
        const i64 widening = std::clamp<i64>(i64{one} * (radius - far) / radius, -one, one);
        const i64 level =
            std::clamp<i64>(i64{one} * (along(to_home, t.fire_from) >> fine_shift) / (2 * radius),
                            -one / 2, one / 2);
        way = unit30(sum(widen(round), sum(share(widening, r), share(level, t.fire_from))));
        speed = pace;
        thrusters = true;
        t.returning = false;
    } else {
        if (home_away > home_room)
            t.returning = true;
        else if (home_away <= home_room / 2)
            t.returning = false;
        if (t.returning) {
            way = unit30(to_home);
            speed = std::min(std::max<i64>(pace / 2, 1), std::max<i64>(home_away / 16, 4));
        }
    }

    // The controls: the turn toward the way, the throttle once the nose is near it, and the
    // thrusters across.
    ship.want_yaw = ship.want_pitch = 0;
    player_thrusters = {};
    assist_player = true;
    player_throttle = 0;
    if (way == vec{})
        return true;
    const auto aim =
        aim_at_place(0, place_of(sum(widen(ship.at), {way.x >> 8, way.y >> 8, way.z >> 8})));
    const i32 turn = numbers_.wingman_tug_turn;
    const i32 ticks = std::max(1, env_.frame_ticks);
    ship.want_yaw = std::clamp(aim.yaw_error, -turn, turn) * ticks;
    ship.want_pitch = std::clamp(aim.pitch_error, -turn, turn) * ticks;
    const i64 lined = along(widen(way), nose);
    if (lined > i64{one} / 2)
        player_throttle = static_cast<i32>(speed);
    else if (lined > 0)
        player_throttle = static_cast<i32>(speed / 2);
    if (thrusters) {
        // (A thruster is worked only where the ship is not already going the other way, which the
        // flight assist takes off sooner than the thruster would.)
        const vec velocity = velocity_of(ship);
        const i64 most =
            (numbers_.thruster_top > 0 ? i64{numbers_.thruster_top} : top) * to_fine_speed(1);
        const auto order = [&](const vec& axis) -> i32 {
            const i64 part = along(widen(way), axis);
            if (part > -thruster_least && part < thruster_least)
                return 0;
            const i32 sign = part > 0 ? 1 : -1;
            const i64 going = along(widen(velocity), axis) * sign;
            return going >= 0 && going < most ? sign : 0;
        };
        player_thrusters.sway = order(right);
        player_thrusters.heave = order(up);
        // (Astern only, to back out: ahead is the main drive's.)
        if (lined < -(i64{one} / 2))
            player_thrusters.surge = -1;
    }
    return true;
}

} // namespace starspeed::games::combat::wide
