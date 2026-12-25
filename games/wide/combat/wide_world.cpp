#include "games/wide/combat/wide_world.h"

#include "core/fnv.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/world/species_ids.h"
#include "games/wide/combat/gyro.h"
#include "games/wide/combat/wide_species.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <utility>

namespace starspeed::games::combat::wide {

namespace {

using i32 = std::int32_t;
using i64 = std::int64_t;

/// A fine unit is 1/256 of a unit.
constexpr int fine_shift = 8;
/// The world's edge in fine units: a body that leaves it has fled.
constexpr i64 world_edge = i64{1} << 30;

/// 16-bit angle units to the 32-bit angles of the wide maths.
constexpr i64 to_angle = 65536;

i64 abs64(i64 v) {
    return v < 0 ? -v : v;
}

/// `v` held to `-limit..limit`.
i64 clamp_to(i64 v, i64 limit) {
    return std::min(std::max(v, -limit), limit);
}

/// A number held to what 32 bits take.
i32 narrow(i64 v) {
    return static_cast<i32>(
        std::clamp<i64>(v, std::numeric_limits<i32>::min(), std::numeric_limits<i32>::max()));
}

/// The 16-bit angle (signed, as the flat world's differences of angles are) nearest to `a`.
i32 signed16(angle a) {
    return static_cast<std::int16_t>(static_cast<std::uint16_t>((a + 0x8000u) >> 16));
}

vec64 widen(const vec& v) {
    return {v.x, v.y, v.z};
}

vec64 minus(const vec& a, const vec& b) {
    return {static_cast<i64>(a.x) - b.x, static_cast<i64>(a.y) - b.y, static_cast<i64>(a.z) - b.z};
}

vec64 plus(const vec64& a, const vec64& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

/// A vector of 64 bits held within the world's edge and made 32 bits.
vec held_in_world(const vec64& v) {
    constexpr i64 reach = world_edge + world_edge / 2;
    return {narrow(clamp_to(v.x, reach)), narrow(clamp_to(v.y, reach)),
            narrow(clamp_to(v.z, reach))};
}

/// `n / d` for positive `d`, rounded toward zero (what `/` does).
i64 divide(i64 n, i64 d) {
    return n / d;
}

/// `v` made shorter by `by`, along its own direction, and 0 when that is all of it.
void shrink(vec& v, i64 by) {
    if (by <= 0)
        return;
    const i64 len = length(widen(v));
    if (len <= by) {
        v = {};
        return;
    }
    v = {static_cast<i32>(divide(static_cast<i64>(v.x) * (len - by), len)),
         static_cast<i32>(divide(static_cast<i64>(v.y) * (len - by), len)),
         static_cast<i32>(divide(static_cast<i64>(v.z) * (len - by), len))};
}

/// `shrink` for a body's drift with the part of its velocity below a fine unit (`drift_frac`) that
/// gravity keeps: the part is made shorter in the same proportion, and is 0 when the drift is.
void shrink(vec& v, vec& frac, i64 by) {
    if (by <= 0)
        return;
    const i64 len = length(widen(v));
    if (len <= by) {
        v = {};
        frac = {};
        return;
    }
    frac = {static_cast<i32>(static_cast<i64>(frac.x) * (len - by) / len),
            static_cast<i32>(static_cast<i64>(frac.y) * (len - by) / len),
            static_cast<i32>(static_cast<i64>(frac.z) * (len - by) / len)};
    shrink(v, by);
}

/// The part `k` of `n` of a turn of `total` (2^32 to the turn, signed), as an angle.
angle share_of(i64 total, int k, int n) {
    return static_cast<angle>(static_cast<std::uint32_t>(static_cast<i64>(divide(total * k, n))));
}

/// The part `k` of `n` of a turn about the body's axes.
vec64 part_of(const vec64& total, int k, int n) {
    return {divide(total.x * k, n), divide(total.y * k, n), divide(total.z * k, n)};
}

} // namespace

wide_world::wide_world(environment env, fight_world numbers)
    : bodies(static_cast<std::size_t>(env.shape.objects)), sight(env.numbers.sight_range),
      env_(env), numbers_(numbers), asked_(static_cast<std::size_t>(env.shape.objects)) {}

// ---- the table -------------------------------------------------------------------------------

/// The body at `index`, or a free body that belongs to nothing beyond the table.
body& wide_world::beside(int index) {
    if (index >= 0 && index < capacity())
        return bodies[static_cast<std::size_t>(index)];
    beyond_ = body{};
    return beyond_;
}

/// The first free place, cleared; -1 when there is none (the last slot is never handed out again).
int wide_world::allocate() {
    for (int i = 0; i < capacity(); ++i) {
        if (bodies[static_cast<std::size_t>(i)].state() == 0) {
            // (A new body is set down in the slot: the count goes on from the last one's.)
            const auto set_downs = bodies[static_cast<std::size_t>(i)].set_downs;
            bodies[static_cast<std::size_t>(i)] = body{};
            bodies[static_cast<std::size_t>(i)].set_downs = set_downs + 1;
            asked_[static_cast<std::size_t>(i)] = {};
            if (bumped_by == i)
                bumped_by = -1; // (a new body is not what bumped the ship)
            std::erase_if(rests_, [i](const rest& r) { return r.a == i || r.b == i; });
            count = std::max(count, i + 1);
            return i;
        }
    }
    return -1;
}

bool wide_world::side_alive(int owner) const {
    for (int i = 0; i < count; ++i)
        if (bodies[static_cast<std::size_t>(i)].state() != 0 &&
            bodies[static_cast<std::size_t>(i)].owner == owner)
            return true;
    return false;
}

/// As the flat world's removal: the score for an enemy ship, the player's weapons that homed on it,
/// the end of the fight when the last enemy goes, the parts that ride on it.
void wide_world::remove(int index) {
    auto& o = bodies[static_cast<std::size_t>(index)];
    if (o.state() == 0 || o.category == 8)
        return; // (scenery stays whatever happens to the fight)
    if (on_remove)
        on_remove(*this, index);
    const auto old_category = o.category;
    const auto old_owner = o.owner;
    const auto hull = o.hull;
    const auto old_state = static_cast<std::uint16_t>(o.state() & 0x7FFF);
    const auto old_guidance = o.kind;
    o.set_state(0);
    std::erase_if(rests_, [index](const rest& r) { return r.a == index || r.b == index; });
    if (index == wingman_.craft)
        wingman_.craft = -1;
    if (index == viewpoint && index != 0) {
        viewpoint = 0;
        emit(event::kind::view_lost);
    }
    if (old_state == 0x102 || old_state == 0x103) {
        std::erase(launched, index);
        if (old_guidance == 0)
            std::erase(unguided, index);
    }
    const bool counts =
        old_category > 2 && !(env_.options.parts_score_nothing && old_category == 7);
    if (counts && is_enemy(old_owner) && !crossfire)
        score += hull * env_.numbers.score_per_hull;
    if (counts && is_enemy(old_owner)) {
        for (int j = 0; j < count; ++j) {
            auto& other = bodies[static_cast<std::size_t>(j)];
            if (other.state() != 0 && other.category == 2 && other.owner == 1 && other.kind != 0 &&
                other.target == index)
                remove(j);
        }
    }
    if (old_category != 6 && old_owner != 1 && old_owner != 0 && !side_alive(env_.species) &&
        std::none_of(env_.allies.begin(), env_.allies.end(),
                     [this](int ally) { return side_alive(ally); })) {
        emit(event::kind::cleared);
        finish(phase == 3 ? fight_message::scavenge_gone : fight_message::scavenge_destroyed);
    }
    if (old_category == 6) {
        if (!over)
            emit(event::kind::cleared);
        finish(fight_message::scavenge_surrender);
        for (int pass = 0; pass < 2; ++pass)
            for (int j = 0; j < count; ++j) {
                const auto& other = bodies[static_cast<std::size_t>(j)];
                if (!(other.owner & 0x80) && (other.owner & 0x7F) != 1)
                    remove(j);
            }
    }
    if (index == count - 1) {
        do {
            --count;
        } while (count > 0 && bodies[static_cast<std::size_t>(count - 1)].state() == 0);
        return;
    }
    if (index + 1 < capacity() && bodies[static_cast<std::size_t>(index + 1)].category == 7)
        remove(index + 1);
}

/// A body's velocity in fine units a frame: its nose times its speed, plus its drift (held to 32
/// bits as a drift is).
vec wide_world::velocity_of(const body& o) const {
    const i64 sp = static_cast<i64>(o.speed) * to_fine_speed(1);
    return {narrow(mul30(sp, o.facing[1]) + o.drift.x), narrow(mul30(sp, o.facing[4]) + o.drift.y),
            narrow(mul30(sp, o.facing[7]) + o.drift.z)};
}

std::array<std::int32_t, 3> wide_world::velocity_in_speed_units(int index) const {
    const vec v = velocity_of(bodies[static_cast<std::size_t>(index)]);
    const std::int32_t unit = std::max(1, to_fine_speed(1));
    return {v.x / unit, v.y / unit, v.z / unit};
}

wide_world::nose_motion wide_world::motion_by_nose(int index) const {
    const body& o = bodies[static_cast<std::size_t>(index)];
    const vec v = velocity_of(o);
    const i64 unit = std::max(1, to_fine_speed(1));
    const i64 along = mul30(v.x, o.facing[1]) + mul30(v.y, o.facing[4]) + mul30(v.z, o.facing[7]);
    const i64 whole = length({v.x, v.y, v.z});
    const auto nearest = [unit](i64 fine) {
        return narrow((fine < 0 ? fine - unit / 2 : fine + unit / 2) / unit);
    };
    return {nearest(whole), nearest(along)};
}

/// Whether a body's drift is left alone at the end of a frame (no thrust cancelling, no decay):
/// a shot in flight when `shots_inherit_velocity` is on (it carries its shooter's velocity for its
/// life; a craft, which has an engine of its own, is not one of those: a guided one, or one the
/// player launched, which the player flies at its throttle, armed or not, starts with the
/// launcher's velocity and its thrust cancels that like any craft's), and a blast when
/// `explosion_keeps_velocity` is on. A spark (a shot that struck and tumbles away) is not a shot
/// here.
bool wide_world::keeps_drift(const body& o) const {
    if (o.eject > 0)
        return true; // (a craft being pushed out of its bay coasts on the push it was given)
    if ((o.owner & 0x80) == 0 && (o.category == 1 || o.category == 2))
        return numbers_.shots_inherit_velocity != 0 && o.kind == 0 && o.launch_type < 0;
    return o.category == 0 && (o.owner & 0x80) != 0 && numbers_.explosion_keeps_velocity != 0;
}

/// An explosion where the victim was (its two angles from the fight's generator, as the flat
/// world's).
void wide_world::explode(int victim) {
    blast_from(victim);
    const int n = allocate();
    if (n < 0)
        return;
    auto& e = bodies[static_cast<std::size_t>(n)];
    const auto& v = bodies[static_cast<std::size_t>(victim)];
    e.set_state(0x8000);
    e.timer = env_.numbers.explosion_life;
    e.cooldown = 0;
    e.speed = 0;
    // The blast goes on with the victim's velocity when the pack asks (then it is kept, see
    // `keeps_drift`); else it stops where the victim was.
    if (numbers_.explosion_keeps_velocity != 0)
        e.drift = velocity_of(v);
    const auto heading = static_cast<angle>(env_.rng->next15() << 1) << 16;
    const auto pitch = static_cast<angle>(env_.rng->next15() << 1) << 16;
    e.set_angles(heading, pitch, 0);
    e.at = e.previous = v.at;
    e.radius = v.radius;
    emit(event::kind::sound, 9);
}

std::uint16_t wide_world::next_explosion_model(int index) {
    auto& e = bodies[static_cast<std::size_t>(index)];
    if (e.cooldown > 6)
        e.cooldown = 6;
    e.model = static_cast<std::uint16_t>(e.cooldown + 6);
    ++e.cooldown;
    return e.model;
}

std::uint16_t wide_world::explosion_model_next(int index) const {
    const auto& e = bodies[static_cast<std::size_t>(index)];
    return static_cast<std::uint16_t>(std::min<std::int32_t>(e.cooldown, 6) + 6);
}

void wide_world::face(int index, std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll) {
    bodies.at(static_cast<std::size_t>(index))
        .set_angles(static_cast<angle>(heading) << 16, static_cast<angle>(pitch) << 16,
                    static_cast<angle>(roll) << 16);
}

void wide_world::to_origin(int index) {
    auto& o = bodies.at(static_cast<std::size_t>(index));
    o.at = o.previous = {};
    ++o.set_downs;
    o.drift = {};
    o.drift_frac = {};
    o.fall = {};
    o.spin = {};
    o.speed = 0;
    o.set_angles(0, 0, 0);
    // A hull may lie across the origin: the body is moved out of it along the axis of the least
    // overlap (the deepest overlap first, a few steps at most), so that it does not start inside
    // it.
    for (int step = 0; step < 8; ++step) {
        overlap deepest;
        for (int i = 0; i < count; ++i) {
            if (i == index || !may_touch(index, i))
                continue;
            const auto t =
                touch(shape_of_body(index), pose_of(index), shape_of_body(i), pose_of(i));
            if (t.hit && (!deepest.hit || t.depth > deepest.depth))
                deepest = t;
        }
        if (!deepest.hit)
            break;
        const i64 out = deepest.depth + 1;
        const vec64 away{mul30(deepest.normal.x, out), mul30(deepest.normal.y, out),
                         mul30(deepest.normal.z, out)};
        o.at = o.previous = held_in_world(plus(widen(o.at), away));
    }
}

// ---- scenery ---------------------------------------------------------------------------------

int wide_world::add_scenery(const scenery_spec& spec) {
    constexpr i64 reach = world_edge + world_edge / 2;
    if (scenery_ >= numbers_.scenery_bodies || spec.radius < 1 || spec.radius > 8388607 ||
        spec.turn > 0x7FFFFFFFu || abs64(spec.at.x) > reach || abs64(spec.at.y) > reach ||
        abs64(spec.at.z) > reach)
        return -1;
    if (spec.dock) {
        const auto& d = *spec.dock;
        const auto within = [](i64 v, i64 low, i64 high) { return v >= low && v <= high; };
        if (!within(d.tolerance, 1, 65536) || !within(d.approach, d.tolerance, 65536) ||
            !within(d.speed, 0, 255) || !within(d.lined, 0, 32767) || !within(d.hold, 1, 65535) ||
            !within(d.at[0], -(1 << 20), 1 << 20) || !within(d.at[1], -(1 << 20), 1 << 20) ||
            !within(d.at[2], -(1 << 20), 1 << 20))
            return -1;
    }
    if (spec.hull.size() > 64 || spec.hull_unit < 1 || spec.hull_unit > 64)
        return -1;
    for (const auto& b : spec.hull) {
        // (What the contact maths holds: within 2^26 fine units, 262,144 units, of the middle.)
        for (const std::int64_t v :
             {std::int64_t{b.x}, std::int64_t{b.y}, std::int64_t{b.z}, std::int64_t{b.x} + b.dx,
              std::int64_t{b.y} + b.dy, std::int64_t{b.z} + b.dz})
            if (abs64(v) * spec.hull_unit > 262144)
                return -1;
    }
    const int n = allocate();
    if (n < 0)
        return -1;
    auto& o = bodies[static_cast<std::size_t>(n)];
    o.model = spec.model;
    o.set_state(8);
    o.at = o.previous = spec.at;
    o.set_facing(spec.facing);
    o.radius = spec.radius;
    o.kind = spec.solid ? 1 : 0;
    o.spin = {0, 0, static_cast<i32>(spec.turn)};
    o.mass = std::max(spec.mass, 0);
    ++scenery_;
    if (!spec.hull.empty() || spec.dock) {
        scenery_extra extra;
        if (!spec.hull.empty())
            extra.hull =
                shape_of(std::span<const hit_box>(spec.hull.data(),
                                                  std::min<std::size_t>(spec.hull.size(), 64)),
                         spec.radius, shape_parts{.unit = spec.hull_unit});
        extra.dock = spec.dock;
        extras_[n] = std::move(extra);
    }
    return n;
}

void wide_world::clear_scenery() {
    for (int i = 0; i < count; ++i)
        if (bodies[static_cast<std::size_t>(i)].category == 8) {
            const auto set_downs = bodies[static_cast<std::size_t>(i)].set_downs;
            bodies[static_cast<std::size_t>(i)] = body{};
            bodies[static_cast<std::size_t>(i)].set_downs = set_downs + 1;
            asked_[static_cast<std::size_t>(i)] = {};
        }
    while (count > 0 && bodies[static_cast<std::size_t>(count - 1)].state() == 0)
        --count;
    scenery_ = 0;
    extras_.clear();
}

int wide_world::add_sky(const sky_spec& spec) {
    constexpr i64 most = i64{1} << 40;
    if (static_cast<int>(sky_.size()) >= numbers_.sky_bodies || spec.radius < 1 ||
        spec.radius > most || abs64(spec.at[0]) > most || abs64(spec.at[1]) > most ||
        abs64(spec.at[2]) > most || spec.mass > (std::uint64_t{1} << 48) || spec.mass_shift < 0 ||
        spec.mass_shift > 24 || spec.turn > 0x7FFFFFFFu)
        return -1;
    sky_.push_back(spec);
    return static_cast<int>(sky_.size()) - 1;
}

void wide_world::clear_sky() {
    sky_.clear();
}

sky_sight wide_world::sky_from_eye(int eye, int index) const {
    return sky_seen_from(eye_at(eye), index);
}

sky_sight wide_world::sky_from_view(int eye, int index) const {
    return sky_seen_from(view_eye_at(eye), index);
}

sky_sight wide_world::sky_seen_from(const vec& at, int index) const {
    const auto& b = sky_[static_cast<std::size_t>(index)];
    sky_sight out;
    out.offset = {(i64{b.at[0]} << fine_shift) - at.x, (i64{b.at[1]} << fine_shift) - at.y,
                  (i64{b.at[2]} << fine_shift) - at.z};
    out.length = length(out.offset);
    return out;
}

/// Every body of scenery turns about its own up by its spin, and is made a rotation again.
void wide_world::turn_scenery() {
    for (auto& b : sky_)
        if (b.turn != 0)
            b.facing = orthonormal(turned(b.facing, static_cast<angle>(b.turn), 0, 0));
    for (int i = 0; i < count; ++i) {
        auto& o = bodies[static_cast<std::size_t>(i)];
        if (o.state() == 0 || o.category != 8 || o.spin.z == 0)
            continue;
        o.facing = orthonormal(turned(o.facing, static_cast<angle>(o.spin.z), 0, 0));
    }
}

/// What drift a body has toward the surface it was put out of (`n`, the surface's unit normal in
/// Q30) is taken off it, so that it slides along the surface and is not caught in it.
void wide_world::slide_off(body& o, const vec& n) {
    if (o.fall.x != 0 || o.fall.y != 0 || o.fall.z != 0) {
        const i64 into = -(mul30(o.fall.x, n.x) + mul30(o.fall.y, n.y) + mul30(o.fall.z, n.z));
        if (into > 0)
            o.fall = {narrow(o.fall.x + mul30(n.x, into)), narrow(o.fall.y + mul30(n.y, into)),
                      narrow(o.fall.z + mul30(n.z, into))};
    }
    if (o.drift_frac.x != 0 || o.drift_frac.y != 0 || o.drift_frac.z != 0) {
        // (The velocity with the part gravity keeps below a fine unit, in 2^-16 of one: the
        // inward part is taken off that too, and what is left is kept as it was.)
        const i64 whole[3] = {(static_cast<i64>(o.drift.x) << 16) + o.drift_frac.x,
                              (static_cast<i64>(o.drift.y) << 16) + o.drift_frac.y,
                              (static_cast<i64>(o.drift.z) << 16) + o.drift_frac.z};
        const i64 into = -(mul30(whole[0], n.x) + mul30(whole[1], n.y) + mul30(whole[2], n.z));
        if (into > 0) {
            const i64 moved[3] = {whole[0] + mul30(n.x, into), whole[1] + mul30(n.y, into),
                                  whole[2] + mul30(n.z, into)};
            o.drift = {narrow(moved[0] >> 16), narrow(moved[1] >> 16), narrow(moved[2] >> 16)};
            o.drift_frac = {static_cast<i32>(moved[0] & 0xFFFF),
                            static_cast<i32>(moved[1] & 0xFFFF),
                            static_cast<i32>(moved[2] & 0xFFFF)};
        }
        return;
    }
    const i64 inward = -(mul30(o.drift.x, n.x) + mul30(o.drift.y, n.y) + mul30(o.drift.z, n.z));
    if (inward > 0)
        o.drift = {narrow(o.drift.x + mul30(n.x, inward)), narrow(o.drift.y + mul30(n.y, inward)),
                   narrow(o.drift.z + mul30(n.z, inward))};
}

/// A body inside the hull boxes of the body of scenery `s` is pushed out along the way the deepest
/// overlap says, by its depth and a unit more, and what drift it had toward the hull is taken off
/// (it slides along the hull), up to four times for a hull that is not convex. The player's ship is
/// left alone within `approach` of the body's docking place (the final approach).
void wide_world::keep_out_of_hull(int i, int s, const shape& hull) {
    auto& o = bodies[static_cast<std::size_t>(i)];
    const auto& ark = bodies[static_cast<std::size_t>(s)];
    const auto& mine = shape_of_body(i);
    // (A craft being recalled goes with the ship: while the ship is in the final approach, its way
    // to the bay and into it is as free of the hull as the ship's own.)
    if (i == 0 || (o.recall != 0 && !(o.owner & 0x80)))
        if (const auto& dock = extras_.at(s).dock) {
            const vec64 mark = dock_mark(ark, *dock);
            const auto& ship = bodies[0];
            const vec64 d{mark.x - ship.at.x, mark.y - ship.at.y, mark.z - ship.at.z};
            if (length(d) < (i64{dock->approach} << fine_shift))
                return;
        }
    for (int pass = 0; pass < 4; ++pass) {
        if (length(minus(o.at, ark.at)) >= hull.bound + mine.bound)
            return;
        const auto hit = touch(mine, pose_of(i), hull, pose_of(s));
        if (!hit.hit)
            return;
        const i64 to = hit.depth + 1;
        o.at = held_in_world({static_cast<i64>(o.at.x) + mul30(hit.normal.x, to),
                              static_cast<i64>(o.at.y) + mul30(hit.normal.y, to),
                              static_cast<i64>(o.at.z) + mul30(hit.normal.z, to)});
        slide_off(o, hit.normal);
    }
}

/// Where a body's docking place is in the world (fine units).
vec64 wide_world::dock_mark(const body& ark, const dock_spec& dock) const {
    const vec64 off =
        rotate(ark.facing, {static_cast<i64>(dock.at[0]) * 256, static_cast<i64>(dock.at[1]) * 256,
                            static_cast<i64>(dock.at[2]) * 256});
    return {static_cast<i64>(ark.at.x) + off.x, static_cast<i64>(ark.at.y) + off.y,
            static_cast<i64>(ark.at.z) + off.z};
}

std::optional<wide_world::dock_place> wide_world::dock_place_of(int index) const {
    const auto found = extras_.find(index);
    if (found == extras_.end() || !found->second.dock || index < 0 || index >= count)
        return std::nullopt;
    const auto& ark = bodies[static_cast<std::size_t>(index)];
    const auto& dock = *found->second.dock;
    const auto wide_angle = [](std::int16_t a) {
        return static_cast<angle>(static_cast<std::uint16_t>(a)) << 16;
    };
    return dock_place{
        dock_mark(ark, dock),
        multiply(ark.facing, from_angles(wide_angle(dock.turn[0]), wide_angle(dock.turn[1]),
                                         wide_angle(dock.turn[2])))};
}

const shape* wide_world::scenery_hull(int index) const {
    const auto found = extras_.find(index);
    return found != extras_.end() && found->second.hull ? &*found->second.hull : nullptr;
}

bool wide_world::is_docked(int index) const {
    const auto found = extras_.find(index);
    return found != extras_.end() && found->second.docked;
}

/// The player's ship against each docking place: the terms of `dock_spec` met for `hold` frames in
/// a row emit `docked` once; the ship's leaving to twice the tolerance lets it dock again.
void wide_world::check_docks() {
    if (count == 0 || bodies[0].state() == 0)
        return;
    const auto& ship = bodies[0];
    for (auto& [index, extra] : extras_) {
        if (!extra.dock)
            continue;
        const auto& ark = bodies[static_cast<std::size_t>(index)];
        const auto& dock = *extra.dock;
        const vec64 mark = dock_mark(ark, dock);
        const i64 distance = length({mark.x - ship.at.x, mark.y - ship.at.y, mark.z - ship.at.z});
        const i64 tolerance = i64{dock.tolerance} << fine_shift;
        // (What is told of the approach and the leaving changes nothing in the fight.)
        const i64 approach = i64{dock.approach} << fine_shift;
        if (!std::exchange(extra.looked, true)) {
            // (Where the ship is as the fight is first stepped is no coming: a cockpit begun, or a
            // saved game loaded, near a dock or at it tells nothing of it until the ship moves.)
            extra.approached = distance <= approach;
            extra.there_at_start = distance <= 2 * tolerance;
        } else if (distance <= approach && !extra.approached) {
            extra.approached = true;
            emit(event::kind::dock_approach, index);
        } else if (distance > 2 * approach) {
            extra.approached = false;
        }
        if (distance > 2 * tolerance) {
            if (extra.docked)
                emit(event::kind::undocked, index);
            extra.docked = false;
            extra.held = 0;
            extra.there_at_start = false;
            continue;
        }
        // The ship lined up with the mark's orientation (the body's frame turned by the mark's own
        // turn): its nose and its up within `lined` of the mark's.
        const auto wide_angle = [](std::int16_t a) {
            return static_cast<angle>(static_cast<std::uint16_t>(a)) << 16;
        };
        const mat aim =
            multiply(ark.facing, from_angles(wide_angle(dock.turn[0]), wide_angle(dock.turn[1]),
                                             wide_angle(dock.turn[2])));
        const i64 cosine = cos30(static_cast<angle>(dock.lined) << 16);
        const auto along = [&](std::size_t column) {
            return mul30(ship.facing[column], aim[column]) +
                   mul30(ship.facing[column + 3], aim[column + 3]) +
                   mul30(ship.facing[column + 6], aim[column + 6]);
        };
        // The ship's speed with the drift: the nose's and the drift's together.
        const i64 along_nose = static_cast<i64>(ship.speed) * to_fine_speed(1);
        const vec64 velocity{mul30(along_nose, ship.facing[1]) + ship.drift.x,
                             mul30(along_nose, ship.facing[4]) + ship.drift.y,
                             mul30(along_nose, ship.facing[7]) + ship.drift.z};
        const bool met = distance <= tolerance && along(1) >= cosine && along(2) >= cosine &&
                         length(velocity) <= static_cast<i64>(to_fine_speed(dock.speed));
        extra.held = met ? std::min(extra.held + 1, 65535) : 0;
        if (extra.held >= dock.hold && !extra.docked) {
            extra.docked = true;
            emit(event::kind::docked, index, std::exchange(extra.there_at_start, false) ? 1 : 0);
        }
    }
}

/// A ship, craft, pod or the player's ship that is inside a solid body of scenery (its middle
/// nearer than the sphere's radius and the body's own bound) is put on the sphere's surface along
/// the line from the sphere's middle, and what drift it has toward the middle is taken off: it
/// slides along the surface and cannot be caught in it, whichever way it came.
void wide_world::keep_out_of_scenery() {
    for (int s = 0; s < count; ++s) {
        const auto& sphere = bodies[static_cast<std::size_t>(s)];
        if (sphere.state() == 0 || sphere.category != 8 || sphere.kind == 0)
            continue;
        const i64 radius = static_cast<i64>(sphere.radius) << fine_shift;
        const auto extra = extras_.find(s);
        const shape* hull =
            extra != extras_.end() && extra->second.hull ? &*extra->second.hull : nullptr;
        for (int i = 0; i < count; ++i) {
            auto& o = bodies[static_cast<std::size_t>(i)];
            if (o.state() == 0 || (o.owner & 0x80) ||
                !(o.category == 3 || o.category == 4 || o.category == 5 || o.category == 6))
                continue;
            if (hull) {
                keep_out_of_hull(i, s, *hull);
                continue;
            }
            const vec64 d = minus(o.at, sphere.at);
            const i64 distance = length(d);
            const i64 least = radius + shape_of_body(i).bound;
            if (distance >= least)
                continue;
            const vec n = distance > 0 ? unit30(d) : vec{0, 0, one};
            const i64 to = least + 1;
            o.at = held_in_world({static_cast<i64>(sphere.at.x) + mul30(n.x, to),
                                  static_cast<i64>(sphere.at.y) + mul30(n.y, to),
                                  static_cast<i64>(sphere.at.z) + mul30(n.z, to)});
            slide_off(o, n);
        }
    }
}

// ---- looking ---------------------------------------------------------------------------------

/// Where the eye of `index` is.
vec wide_world::eye_at(int index) const {
    const auto& o = bodies[static_cast<std::size_t>(index)];
    if (index != 0 || (eye_offset[0] == 0 && eye_offset[1] == 0 && eye_offset[2] == 0))
        return o.at;
    const auto off = rotate(o.facing, {static_cast<i64>(eye_offset[0]) * 256,
                                       static_cast<i64>(eye_offset[1]) * 256,
                                       static_cast<i64>(eye_offset[2]) * 256});
    return held_in_world(plus(widen(o.at), off));
}

/// Where the view of `index` is from: the free eye's place, if it is the view of this body, else
/// the window's place, for the body whose view looks out of the window.
vec wide_world::view_eye_at(int index) const {
    if (view_is_free(index))
        return camera->at;
    if (!window || window->viewer != index)
        return eye_at(index);
    const auto& o = bodies[static_cast<std::size_t>(index)];
    const auto off = rotate(o.facing, {static_cast<i64>(window->offset[0]) * 256,
                                       static_cast<i64>(window->offset[1]) * 256,
                                       static_cast<i64>(window->offset[2]) * 256});
    return held_in_world(plus(widen(o.at), off));
}

/// The attitude of the view of `index`: the body's, turned by the window's yaw and then its pitch
/// where the body's view looks out of the window.
mat wide_world::view_facing(int index) const {
    if (view_is_free(index))
        return camera->facing;
    const auto& o = bodies[static_cast<std::size_t>(index)];
    if (!window || window->viewer != index)
        return o.facing;
    return multiply(o.facing, from_angles(static_cast<angle>(window->yaw) << 16,
                                          static_cast<angle>(window->pitch) << 16, 0));
}

free_eye wide_world::aimed_eye(int viewer, const vec& at, const vec& look_at, angle roll) {
    free_eye e;
    e.viewer = viewer;
    e.at = at;
    vec64 d = minus(look_at, at);
    // (Cut down to what the squares below hold; the way it points is kept to well within a part in
    // a billion.)
    while (std::max({std::llabs(d.x), std::llabs(d.y), std::llabs(d.z)}) >= (i64{1} << 30))
        d = {d.x >> 1, d.y >> 1, d.z >> 1};
    const angle heading = atan2_turn(d.y, d.x);
    const auto ground =
        static_cast<i64>(isqrt64(static_cast<std::uint64_t>(d.x * d.x + d.y * d.y)));
    const angle pitch = atan2_turn(ground, d.z);
    e.facing = from_angles(heading, pitch, roll);
    return e;
}

std::optional<free_eye> wide_world::eye_beside(int viewer,
                                               const std::array<std::int32_t, 3>& offset,
                                               const std::array<std::int32_t, 3>& look_at,
                                               angle roll) const {
    if (viewer < 0 || viewer >= capacity())
        return std::nullopt;
    const auto& o = bodies[static_cast<std::size_t>(viewer)];
    const auto place = [&](const std::array<std::int32_t, 3>& along) {
        const auto off =
            rotate(o.facing, {static_cast<i64>(along[0]) * 256, static_cast<i64>(along[1]) * 256,
                              static_cast<i64>(along[2]) * 256});
        return held_in_world(plus(widen(o.at), off));
    };
    return aimed_eye(viewer, place(offset), place(look_at), roll);
}

namespace {
/// How a body at `from_at` facing `facing` and with radius `from_radius` sees `target`.
wide_aim aim_between(const vec& from_at, const mat& facing, i32 from_radius, const body& target) {
    wide_aim a;
    const vec64 d = minus(target.at, from_at);
    a.dx = static_cast<i32>(d.x >> fine_shift);
    a.dy = static_cast<i32>(d.y >> fine_shift);
    a.dz = static_cast<i32>(d.z >> fine_shift);
    a.distance = length(d);
    const vec64 local = unrotate(facing, d);
    a.yaw_error = signed16(atan2_turn(local.y, local.x));
    const auto ground = static_cast<i64>(
        isqrt64(static_cast<std::uint64_t>(local.x * local.x + local.y * local.y)));
    a.pitch_error = signed16(atan2_turn(ground, local.z));
    a.gap = narrow((a.distance >> fine_shift) - target.radius - from_radius);
    return a;
}
} // namespace

wide_aim wide_world::aim_at(int from, int to) const {
    const auto& f = bodies[static_cast<std::size_t>(from)];
    return aim_between(f.at, f.facing, f.radius, bodies[static_cast<std::size_t>(to)]);
}

wide_aim wide_world::aim_from_eye(int from, int to) const {
    const auto& f = bodies[static_cast<std::size_t>(from)];
    return aim_between(eye_at(from), f.facing, f.radius, bodies[static_cast<std::size_t>(to)]);
}

wide_aim wide_world::aim_at_place(int from, const vec& place) const {
    const auto& f = bodies[static_cast<std::size_t>(from)];
    body mark;
    mark.at = place;
    return aim_between(f.at, f.facing, f.radius, mark);
}

std::array<std::int32_t, 3> wide_world::offset(int from, int to) const {
    const vec64 d =
        minus(bodies[static_cast<std::size_t>(to)].at, bodies[static_cast<std::size_t>(from)].at);
    return {static_cast<i32>(d.x >> fine_shift), static_cast<i32>(d.y >> fine_shift),
            static_cast<i32>(d.z >> fine_shift)};
}

std::array<std::int32_t, 3> wide_world::moved(int index) const {
    const auto& o = bodies[static_cast<std::size_t>(index)];
    // (The difference of the two places' whole units, not the whole units of the difference: the
    // frames' differences then add up to the whole units travelled, whatever each one was.)
    return {(o.at.x >> fine_shift) - (o.previous.x >> fine_shift),
            (o.at.y >> fine_shift) - (o.previous.y >> fine_shift),
            (o.at.z >> fine_shift) - (o.previous.z >> fine_shift)};
}

std::int32_t wide_world::distance(int from, int to) const {
    const vec64 d =
        minus(bodies[static_cast<std::size_t>(to)].at, bodies[static_cast<std::size_t>(from)].at);
    return narrow(length(d) >> fine_shift);
}

/// How fast the two come together: the speed of one against the other along the line between
/// their centres, in speed units.
std::int32_t wide_world::closing(int a, int b) const {
    const auto& p = bodies[static_cast<std::size_t>(a)];
    const auto& q = bodies[static_cast<std::size_t>(b)];
    const i64 fine = to_fine_speed(1);
    auto velocity = [&](const body& o) {
        const i64 s = static_cast<i64>(o.speed) * fine;
        return vec64{mul30(s, o.facing[1]) + o.drift.x, mul30(s, o.facing[4]) + o.drift.y,
                     mul30(s, o.facing[7]) + o.drift.z};
    };
    const vec64 va = velocity(p), vb = velocity(q);
    const vec64 line = minus(q.at, p.at);
    const vec n = unit30(line);
    const i64 along = mul30(va.x - vb.x, n.x) + mul30(va.y - vb.y, n.y) + mul30(va.z - vb.z, n.z);
    return narrow(along / std::max<i64>(1, fine));
}

/// The nearest thing in the sights of `eye`: not the player's side, not a shot or a fixed part,
/// within the sight's cone in both directions.
sighting wide_world::in_sight(int eye) const {
    sighting best;
    const auto& me = bodies[static_cast<std::size_t>(eye)];
    const vec at = eye_at(eye);
    for (int i = 2; i < count; ++i) {
        const auto& o = bodies[static_cast<std::size_t>(i)];
        if (o.owner == player_species || o.state() == 0 || o.owner == 0x80 || o.category == 1 ||
            o.category == 8 || (o.category == 2 && eye == 0))
            continue;
        const vec64 d = minus(o.at, at);
        const i64 reach_units = length(d) >> fine_shift;
        const auto reach = static_cast<std::uint16_t>(std::min<i64>(reach_units, 0x7FFF));
        if (!(reach < best.reach))
            continue;
        const vec64 local = unrotate(me.facing, d);
        const i32 yaw = signed16(atan2_turn(local.y, local.x));
        if (std::abs(yaw) >= env_.numbers.sight_cone)
            continue;
        const auto ground = static_cast<i64>(
            isqrt64(static_cast<std::uint64_t>(local.x * local.x + local.y * local.y)));
        const i32 pitch = signed16(atan2_turn(ground, local.z));
        if (std::abs(pitch) >= env_.numbers.sight_cone)
            continue;
        best.reach = reach;
        best.gap = static_cast<std::int16_t>(
            std::clamp<i64>(static_cast<i64>(reach) - o.radius, -32768, 32767));
        best.index = i;
    }
    return best;
}

/// The target key's choice, as the flat world's.
int wide_world::next_target(int current, const fight_traits& traits, int species) const {
    if (target_held(traits, species))
        return current;
    int at = current < 0 ? 0 : current;
    for (int step = 0; step < count; ++step) {
        if (++at >= count)
            at = 0;
        const auto& o = bodies[static_cast<std::size_t>(at)];
        if (o.state() != 0 && o.owner != 1 && o.category > 2 && o.category != 8 &&
            !(o.model & 0x80))
            return at;
    }
    return -1;
}

bool wide_world::target_held(const fight_traits& traits, int species) const {
    return traits.holds_target || (traits.fading_ships_hold_target && bodies.size() > 2 &&
                                   bodies[2].state() == (species << 8 | 5));
}

// ---- moving ----------------------------------------------------------------------------------

/// The speed of a body that has `speed` units, in fine units a frame.
std::int32_t wide_world::to_fine_speed(std::int32_t speed) const {
    return narrow(static_cast<i64>(speed) * env_.move_ticks * 8);
}

void wide_world::set_turning(int index, const turn_asked& turn) {
    asked_.at(static_cast<std::size_t>(index)) = turn;
}

/// Does the body take part in the contacts?
bool wide_world::may_touch(int a, int b) const {
    const auto& p = bodies[static_cast<std::size_t>(a)];
    const auto& q = bodies[static_cast<std::size_t>(b)];
    auto solid = [](const body& o) {
        return o.state() != 0 && !(o.owner & 0x80) &&
               (o.category == 3 || o.category == 5 || o.category == 6);
    };
    if (!solid(p) || !solid(q))
        return false;
    const bool p_ours = p.owner == 1, q_ours = q.owner == 1;
    if (p_ours && q_ours) {
        // The player's own craft pass through each other; the ship and its craft touch once the
        // craft has left it.
        if (a != 0 && b != 0)
            return false;
        const auto& craft = a == 0 ? q : p;
        // (A craft in the last stage of its recall passes through the ship's hull to its bay.)
        return !(craft.category == 3 && (craft.grace > 0 || craft.recall_stage == 1));
    }
    if (p_ours || q_ours)
        return true;
    return numbers_.ship_ship != 0;
}

/// The mass of the body at `index`.
std::int32_t wide_world::mass_of(int index) const {
    if (index == 0)
        return std::clamp(numbers_.player_mass, 1, 65535);
    const auto& o = bodies[static_cast<std::size_t>(index)];
    return share_left(index, std::clamp(o.mass > 0 ? o.mass : o.hull, 1, 65535));
}

std::int32_t wide_world::share_left(int index, std::int64_t whole) const {
    const auto& o = bodies[static_cast<std::size_t>(index)];
    if (numbers_.part_mass != 0 && o.parts_lost != 0) {
        // (A body that has lost boxes has the share of its mass the boxes it has left weigh.)
        const auto& s = shape_of_body(index);
        if (s.weight_all > 0)
            return static_cast<i32>(std::clamp<i64>(
                whole * static_cast<i64>(s.weight) / static_cast<i64>(s.weight_all), 1, 65535));
    }
    return static_cast<i32>(whole);
}

pose wide_world::pose_of(int index) const {
    const auto& o = bodies[static_cast<std::size_t>(index)];
    return {o.at, o.facing};
}

/// The collision shape of the body at `index`, worked out once for each model and size.
const shape& wide_world::shape_of_body(int index) const {
    const auto& o = bodies[static_cast<std::size_t>(index)];
    const std::uint64_t key = static_cast<std::uint64_t>(o.model) << 32 |
                              static_cast<std::uint32_t>(std::max(o.radius, 0));
    const bool parts = numbers_.part_mass != 0;
    const std::pair<std::uint64_t, std::uint64_t> place{key, parts ? o.parts_lost : 0};
    auto found = shapes_.find(place);
    if (found == shapes_.end()) {
        const auto boxes = env_.boxes->boxes_for(o.model, box_species(o.model));
        found = shapes_
                    .emplace(place, wide::shape_of(boxes, std::max(o.radius, 1),
                                                   shape_parts{parts, parts ? o.parts_lost : 0}))
                    .first;
    }
    return found->second;
}

/// The body at `index` loses box `box` of its model's list (see the header).
bool wide_world::lose_part(int index, int box) {
    if (numbers_.part_mass == 0 || index < 0 || index >= count || box < 0 || box >= 64)
        return false;
    auto& o = bodies[static_cast<std::size_t>(index)];
    if (o.state() == 0 || !(o.category == 3 || o.category == 5 || o.category == 6))
        return false;
    const auto boxes = env_.boxes->boxes_for(o.model, box_species(o.model));
    const std::size_t listed = std::min<std::size_t>(boxes.size(), 64);
    if (static_cast<std::size_t>(box) >= listed)
        return false;
    const std::uint64_t bit = std::uint64_t{1} << box;
    const std::uint64_t all = listed == 64 ? ~std::uint64_t{0} : (std::uint64_t{1} << listed) - 1;
    if ((o.parts_lost & bit) != 0 || (all & ~(o.parts_lost | bit)) == 0)
        return false;
    const vec before = shape_of_body(index).centre_of_mass;
    o.parts_lost |= bit;
    const vec after = shape_of_body(index).centre_of_mass;
    if (numbers_.spin_about_centre != 0) {
        // The centre of mass is another point of the body now, and moves as that point did: the
        // velocity it had plus the spin crossed with how far it is from the old centre.
        const vec64 arm = rotate(o.facing, {static_cast<i64>(after.x) - before.x,
                                            static_cast<i64>(after.y) - before.y,
                                            static_cast<i64>(after.z) - before.z});
        const vec64 turn = rotate(o.facing, {o.spin.x, o.spin.y, -static_cast<i64>(o.spin.z)});
        const vec64 cross{turn.y * arm.z - turn.z * arm.y, turn.z * arm.x - turn.x * arm.z,
                          turn.x * arm.y - turn.y * arm.x};
        constexpr i64 units_per_radian = 683565276;
        const auto change = [](i64 v) {
            return v >= 0 ? (v + units_per_radian / 2) / units_per_radian
                          : -((-v + units_per_radian / 2) / units_per_radian);
        };
        o.drift = {narrow(static_cast<i64>(o.drift.x) + change(cross.x)),
                   narrow(static_cast<i64>(o.drift.y) + change(cross.y)),
                   narrow(static_cast<i64>(o.drift.z) + change(cross.z))};
    }
    return true;
}

/// The pack's numbers as the contact library takes them (speeds in fine units a frame).
contact_numbers wide_world::contact_numbers_of() const {
    contact_numbers n;
    n.restitution = numbers_.restitution;
    n.friction = numbers_.friction;
    n.spin_scale = numbers_.spin_scale;
    const int cap = numbers_.rigid_contacts != 0 && numbers_.rigid_spin_cap > 0
                        ? numbers_.rigid_spin_cap
                        : numbers_.spin_cap;
    n.spin_cap = static_cast<angle>(std::clamp(cap, 0, 0x7FFF)) << 16;
    n.scrape_speed = to_fine_speed(numbers_.scrape_speed);
    n.damage_ref_speed = std::max(1, to_fine_speed(numbers_.damage_ref_speed));
    n.damage_ref = numbers_.damage_ref;
    n.damage_cap = numbers_.damage_cap;
    n.damage_floor_speed = to_fine_speed(numbers_.damage_floor_speed);
    n.damage_ref_mass = std::max(1, numbers_.damage_ref_mass);
    n.rigid = numbers_.rigid_contacts != 0;
    n.damage_energy = numbers_.damage_by_energy != 0;
    return n;
}

/// A reference the pack gives in the player ship's power (`thrust_power_ref`, `hold_power_ref`)
/// as the top speed that power makes (`player_speed_percent`), which is what the body holds. The
/// body's top speed is cut at 32767 (`combat_screen::apply_engines`), so what it would hold is cut
/// where `powered_top` gives it back, or a reference above that would never be reached: the thrust
/// and the torque would lose their share of the power at a very high speed percent.
std::int64_t wide_world::as_top_speed(std::int32_t power) const {
    const i64 most = player_drive_percent > 100
                         ? (i64{32767} * 100 + player_drive_percent - 1) / player_drive_percent
                         : i64{32767};
    return std::clamp<i64>(i64{power} * numbers_.player_speed_percent / 100, 1, most);
}

/// The top speed was made as the powered one times the percent, rounded down, so that dividing
/// rounded up gives the powered one back exactly (a percent of 100 or more).
std::int64_t wide_world::powered_top() const {
    const i64 top = count > 0 ? bodies[0].top_speed : 0;
    if (player_drive_percent <= 100 || top <= 0)
        return top;
    return (top * 100 + player_drive_percent - 1) / player_drive_percent;
}

void wide_world::set_player_turn_percent(std::int32_t percent) {
    if (count <= 0)
        return;
    const i64 rate = i64{env_.numbers.player_turn_rate} * std::max(0, percent) / 100;
    bodies[0].turn_rate = narrow(std::min<i64>(rate, 0xFFFF));
}

/// The most the attitude hold changes the spin of the body at `index` about one axis in a frame.
/// The pack's torque (in sixteenths of a 16-bit angle unit) is made an angle's units, scaled by the
/// ship's mass (and, for the player's ship, by its power), and cut down to whole angle units.
std::int32_t wide_world::hold_torque_of(int index) const {
    const auto& o = bodies[static_cast<std::size_t>(index)];
    if (numbers_.hold_torque <= 0 || (o.category != 5 && o.category != 6))
        return 0;
    i64 torque = static_cast<i64>(numbers_.hold_torque) << 12;
    if (numbers_.hold_mass_ref > 0)
        torque = torque * numbers_.hold_mass_ref /
                 (o.hold_mass > 0 ? share_left(index, o.hold_mass) : mass_of(index));
    if (index == 0) {
        if (!hold_player)
            return 0;
        if (numbers_.hold_power_ref > 0) {
            const i64 full = as_top_speed(numbers_.hold_power_ref);
            torque = torque * std::clamp<i64>(powered_top(), 0, full) / full;
        }
    }
    return narrow(std::min<i64>(torque, 0x7FFFFFFF));
}

/// The most the engines change the player's velocity in a frame (fine units). The pack's number is
/// scaled by the working power (read off the player's top speed) against `thrust_power_ref`.
std::int32_t wide_world::thrust_of_player() const {
    if (numbers_.thrust_accel <= 0 || count <= 0)
        return 0;
    i64 thrust = numbers_.thrust_accel;
    if (numbers_.thrust_power_ref > 0) {
        const i64 full = as_top_speed(numbers_.thrust_power_ref);
        thrust =
            thrust * std::clamp<i64>(powered_top(), 0, full) * player_drive_percent / (full * 100);
    } else {
        thrust = thrust * player_drive_percent / 100;
    }
    return narrow(thrust);
}

/// The change a thruster of `force` makes to the player's velocity in a frame: the force over the
/// mass, with the power cells' share as the main drive has it.
std::int32_t wide_world::thruster_accel_of(std::int32_t force) const {
    if (force <= 0 || count <= 0)
        return 0;
    i64 f = force;
    if (numbers_.thrust_power_ref > 0) {
        const i64 full = as_top_speed(numbers_.thrust_power_ref);
        f = f * std::clamp<i64>(powered_top(), 0, full) / full;
    }
    return narrow(f / mass_of(0));
}

/// The share of a thruster's whole force it has this frame, over the `thruster_ramp` frames (the
/// order itself, -1, 0 or 1, with no ramp).
std::int32_t wide_world::thruster_share(int axis, std::int32_t order) const {
    if (numbers_.thruster_ramp <= 0)
        return std::clamp(order, -1, 1);
    return thruster_level_[axis];
}

/// Each thruster eases toward its order a frame at a time: one frame's share of the ramp more while
/// the key is held, and nothing when it is let go (the push ends at once; the speed it gave fades
/// as `thruster_settle` says).
void wide_world::advance_thruster_levels(bool flown) {
    const i32 ramp = numbers_.thruster_ramp;
    const std::int32_t orders[4] = {player_thrusters.sway, player_thrusters.heave,
                                    player_thrusters.surge, player_thrusters.roll};
    for (int i = 0; i < 4; ++i) {
        const i32 order = std::clamp(orders[i], -1, 1);
        if (ramp <= 0 || !flown || player_throttle < 0 || order == 0)
            thruster_level_[i] = 0;
        else {
            // (An order the other way starts again from its own first step.)
            if (thruster_level_[i] * order < 0)
                thruster_level_[i] = 0;
            thruster_level_[i] = std::clamp(thruster_level_[i] + order, -ramp, ramp);
        }
    }
}

/// Whether the craft at `index` is the craft flown (a craft, not the turret) and the pack gives
/// thrusters to it: the player's ship flies by thrust and one of the craft's numbers is above 0.
bool wide_world::craft_thrusters_work(int index) const {
    if (index < 2 || index != viewpoint || index >= count || numbers_.thrust_accel <= 0)
        return false;
    const auto& o = bodies[static_cast<std::size_t>(index)];
    if (o.category != 3 || o.state() == 0 || o.eject > 0 || o.recall != 0)
        return false;
    return numbers_.craft_thruster_sway > 0 || numbers_.craft_thruster_heave > 0 ||
           numbers_.craft_thruster_surge > 0 || numbers_.craft_thruster_roll > 0;
}

/// Each of the flown craft's thrusters eases toward its order as the tug's do, or goes to 0 (and
/// the burst with it) when no craft with thrusters is flown.
void wide_world::advance_craft_levels() {
    const bool work = craft_thrusters_work(viewpoint);
    if (!work || craft_burst_of_ != viewpoint) {
        craft_burst_ = {};
        craft_burst_of_ = work ? viewpoint : -1;
    }
    const i32 ramp = numbers_.thruster_ramp;
    const std::int32_t orders[4] = {craft_thrusters.sway, craft_thrusters.heave,
                                    craft_thrusters.surge, craft_thrusters.roll};
    for (int i = 0; i < 4; ++i) {
        const i32 order = std::clamp(orders[i], -1, 1);
        if (ramp <= 0 || !work || order == 0)
            craft_level_[i] = 0;
        else {
            if (craft_level_[i] * order < 0)
                craft_level_[i] = 0;
            craft_level_[i] = std::clamp(craft_level_[i] + order, -ramp, ramp);
        }
    }
}

/// The flown craft's thrusters at the end of a frame, on the speed they have given it (its burst,
/// kept in its drift out of the reach of the thrust cancelling): each axis worked changes the
/// burst by its push up to the top, the axes let go fade by `thruster_settle` (all at once with
/// none), and the drift is given what the burst now is.
void wide_world::thrust_craft(body& o) {
    const i64 fps = to_fine_speed(1);
    const i64 ramp = std::max(1, numbers_.thruster_ramp);
    struct axis {
        vec64 axis;
        i64 push;
    };
    const std::int32_t orders[3] = {craft_thrusters.sway, craft_thrusters.heave,
                                    craft_thrusters.surge};
    const std::int32_t forces[3] = {numbers_.craft_thruster_sway, numbers_.craft_thruster_heave,
                                    numbers_.craft_thruster_surge};
    axis axes[3] = {{{o.facing[0], o.facing[3], o.facing[6]}, 0},
                    {{o.facing[2], o.facing[5], o.facing[8]}, 0},
                    {{o.facing[1], o.facing[4], o.facing[7]}, 0}};
    for (int i = 0; i < 3; ++i) {
        const i64 share =
            numbers_.thruster_ramp <= 0 ? std::clamp(orders[i], -1, 1) : craft_level_[i];
        axes[i].push = share * forces[i] / ramp;
    }
    vec64 burst = widen(craft_burst_);
    for (const auto& t : axes)
        if (t.push == 0) {
            const i64 along =
                mul30(burst.x, t.axis.x) + mul30(burst.y, t.axis.y) + mul30(burst.z, t.axis.z);
            const i64 share = numbers_.thruster_settle;
            const i64 less = share <= 0
                                 ? abs64(along)
                                 : std::min(abs64(along), (abs64(along) * share + 999) / 1000);
            const i64 off = along > 0 ? less : -less;
            burst = {burst.x - mul30(off, t.axis.x), burst.y - mul30(off, t.axis.y),
                     burst.z - mul30(off, t.axis.z)};
        }
    for (const auto& t : axes)
        if (t.push != 0) {
            const i64 top = numbers_.craft_thruster_top > 0 ? numbers_.craft_thruster_top
                            : numbers_.thruster_top > 0     ? numbers_.thruster_top
                                                            : std::max(0, o.top_speed);
            const i64 cap = top * fps;
            const i64 along =
                mul30(burst.x, t.axis.x) + mul30(burst.y, t.axis.y) + mul30(burst.z, t.axis.z);
            const i64 next = t.push > 0 ? std::min(along + t.push, std::max(cap, along))
                                        : std::max(along + t.push, std::min(-cap, along));
            const i64 change = next - along;
            burst = {burst.x + mul30(change, t.axis.x), burst.y + mul30(change, t.axis.y),
                     burst.z + mul30(change, t.axis.z)};
        }
    if (length(burst) <= 2)
        burst = {};
    const vec now{narrow(burst.x), narrow(burst.y), narrow(burst.z)};
    o.drift = {o.drift.x - craft_burst_.x + now.x, o.drift.y - craft_burst_.y + now.y,
               o.drift.z - craft_burst_.z + now.z};
    craft_burst_ = now;
}

/// Whether the player's ship flies by thrust: the pack gives it, and the ship is a ship that is
/// there. Its velocity is then held whole in its drift for the frame (`move_all`), so that
/// turning does not turn it, and is put back as a speed along the nose and a drift at the end.
bool wide_world::thrust_flown() const {
    return numbers_.thrust_accel > 0 && count > 0 &&
           (bodies[0].category == 5 || bodies[0].category == 6) && bodies[0].state() != 0;
}

/// How much the maneuvering thrusters are used: the size of the four axes' shares of their whole
/// force taken together, in thousandths of the whole on all four (one axis alone is 500).
std::int32_t wide_world::thruster_use() const {
    if (craft_thrusters_work(viewpoint)) {
        // (The craft flown: its own forces, as the ramp has eased them in.)
        const std::int32_t forces[4] = {numbers_.craft_thruster_sway, numbers_.craft_thruster_heave,
                                        numbers_.craft_thruster_surge,
                                        numbers_.craft_thruster_roll};
        const std::int32_t orders[4] = {craft_thrusters.sway, craft_thrusters.heave,
                                        craft_thrusters.surge, craft_thrusters.roll};
        const i64 scale = std::max(1, numbers_.thruster_ramp);
        std::uint64_t squares = 0;
        for (int i = 0; i < 4; ++i) {
            if (forces[i] <= 0)
                continue;
            const i64 share = std::abs(static_cast<i64>(
                numbers_.thruster_ramp <= 0 ? std::clamp(orders[i], -1, 1) : craft_level_[i]));
            const auto part =
                static_cast<std::uint64_t>(std::min<i64>(share, scale) * 1000 / scale);
            squares += part * part;
        }
        return static_cast<std::int32_t>(isqrt64(squares) / 2);
    }
    if (player_throttle < 0 || !thrust_flown())
        return 0;
    const std::int32_t forces[4] = {numbers_.thruster_sway, numbers_.thruster_heave,
                                    numbers_.thruster_surge, numbers_.thruster_roll};
    const std::int32_t orders[4] = {player_thrusters.sway, player_thrusters.heave,
                                    player_thrusters.surge, player_thrusters.roll};
    const i64 scale = std::max(1, numbers_.thruster_ramp);
    std::uint64_t squares = 0;
    for (int i = 0; i < 4; ++i) {
        if (forces[i] <= 0)
            continue;
        const i64 share = std::abs(static_cast<i64>(thruster_share(i, orders[i])));
        const auto part = static_cast<std::uint64_t>(std::min<i64>(share, scale) * 1000 / scale);
        squares += part * part;
    }
    return static_cast<std::int32_t>(isqrt64(squares) / 2);
}

/// The engines' work on the player's velocity, held whole in its drift, at the end of a frame (the
/// nose is where the ship now points). With the assist on the velocity moves toward the throttle's
/// speed along the nose by at most the thrust, whatever the direction. With it off the throttle's
/// share of the thrust is added along the nose and never takes speed off, except that the share
/// `reverse_fraction` gives is used, with the throttle at its least, to take off motion along the
/// nose (and no more than that). Pushing never raises the speed past the top speed: the engines
/// give no more than that, though a ram can. Without power or a worked throttle there is no push,
/// and the pack's decays act on the velocity as on any drift.
void wide_world::thrust_player() {
    auto& o = bodies[0];
    const i64 fps = to_fine_speed(1);
    const i64 limit = thrust_of_player();
    const i64 top = std::max(0, o.top_speed);
    const vec64 nose{o.facing[1], o.facing[4], o.facing[7]};
    vec64 v = widen(o.drift);
    const i64 asked = std::max<i64>(player_throttle, 0);
    const bool engaged = limit > 0 && player_throttle >= 0 && (assist_player || asked > 0);
    // The maneuvering thrusters: the player's own right and up axes (the nose is the main drive's),
    // each worked by its order this frame.
    const vec64 side{o.facing[0], o.facing[3], o.facing[6]};
    const vec64 up{o.facing[2], o.facing[5], o.facing[8]};
    struct thruster_axis {
        vec64 axis;
        i64 push; // the change this frame, signed
    };
    thruster_axis thrusters[3] = {{side, 0}, {up, 0}, {nose, 0}}; // (the surge: ahead or astern)
    bool thrusting = false;
    if (player_throttle >= 0) {
        const i64 ramp = std::max(1, numbers_.thruster_ramp);
        thrusters[0].push = static_cast<i64>(thruster_share(0, player_thrusters.sway)) *
                            thruster_accel_of(numbers_.thruster_sway) / ramp;
        thrusters[1].push = static_cast<i64>(thruster_share(1, player_thrusters.heave)) *
                            thruster_accel_of(numbers_.thruster_heave) / ramp;
        thrusters[2].push = static_cast<i64>(thruster_share(2, player_thrusters.surge)) *
                            thruster_accel_of(numbers_.thruster_surge) / ramp;
        thrusting = thrusters[0].push != 0 || thrusters[1].push != 0 || thrusters[2].push != 0;
    }
    // The speed the thrusters gave that is fading (`thruster_settle`) is part of the assist's goal,
    // and fades by its share each frame on the axes that are not being pushed.
    const bool fading =
        numbers_.thruster_settle > 0 && limit > 0 && player_throttle >= 0 && assist_player;
    if (!fading)
        burst_ = {};
    else
        for (const auto& t : thrusters)
            if (t.push == 0) {
                const i64 along = mul30(burst_.x, t.axis.x) + mul30(burst_.y, t.axis.y) +
                                  mul30(burst_.z, t.axis.z);
                const i64 less =
                    std::min(abs64(along), (abs64(along) * numbers_.thruster_settle + 999) / 1000);
                const i64 off = along > 0 ? less : -less;
                burst_ = {burst_.x - mul30(off, t.axis.x), burst_.y - mul30(off, t.axis.y),
                          burst_.z - mul30(off, t.axis.z)};
            }
    if (fading && length(burst_) <= 2)
        burst_ = {}; // (what the rounding of the axes leaves)
    if (limit <= 0 || player_throttle < 0 || (!assist_player && asked <= 0))
        spool_level_ = 0; // (the thrust spools up again when it is next wanted)
    if (limit > 0 && player_throttle >= 0) {
        if (assist_player) {
            const i64 want = std::min(asked, top) * fps; // (the engines give no more than the top)
            vec64 goal{mul30(want, nose.x) + burst_.x, mul30(want, nose.y) + burst_.y,
                       mul30(want, nose.z) + burst_.z};
            vec64 gap{goal.x - v.x, goal.y - v.y, goal.z - v.z};
            // (The assist leaves alone the axes the thrusters are worked on.)
            for (const auto& t : thrusters)
                if (t.push != 0) {
                    const i64 along =
                        mul30(gap.x, t.axis.x) + mul30(gap.y, t.axis.y) + mul30(gap.z, t.axis.z);
                    gap = {gap.x - mul30(along, t.axis.x), gap.y - mul30(along, t.axis.y),
                           gap.z - mul30(along, t.axis.z)};
                    goal = {v.x + gap.x, v.y + gap.y, v.z + gap.z};
                }
            // The throttle's feel: asked for more speed, the thrust spools up over
            // `throttle_spool` frames; asked for less, the speed along the nose comes down by at
            // most `throttle_catch_up` a frame (the retro thrusters catching up).
            i64 reach = limit;
            const i64 more = mul30(gap.x, nose.x) + mul30(gap.y, nose.y) + mul30(gap.z, nose.z);
            if (numbers_.throttle_spool > 0) {
                spool_level_ = more > 0 ? std::min(spool_level_ + 1, numbers_.throttle_spool) : 0;
                if (more > 0)
                    reach = std::max<i64>(1, limit * spool_level_ / numbers_.throttle_spool);
            }
            if (const i64 least = std::min<i64>(numbers_.throttle_catch_up, limit);
                least > 0 && more < -least) {
                const i64 extra = more + least; // (negative: what is held back)
                gap = {gap.x - mul30(extra, nose.x), gap.y - mul30(extra, nose.y),
                       gap.z - mul30(extra, nose.z)};
                goal = {v.x + gap.x, v.y + gap.y, v.z + gap.z};
            }
            const i64 len = length(gap);
            if (len <= reach) {
                v = goal;
                o.drift_frac = {}; // (the velocity is the goal's, whole)
            } else
                v = {v.x + gap.x * reach / len, v.y + gap.y * reach / len,
                     v.z + gap.z * reach / len};
        } else if (asked > 0) {
            i64 spooled = limit;
            if (numbers_.throttle_spool > 0) {
                spool_level_ = std::min(spool_level_ + 1, numbers_.throttle_spool);
                spooled = std::max<i64>(1, limit * spool_level_ / numbers_.throttle_spool);
            }
            const i64 push = spooled * std::min(asked, top) / std::max<i64>(1, top);
            vec64 next{v.x + mul30(push, nose.x), v.y + mul30(push, nose.y),
                       v.z + mul30(push, nose.z)};
            const i64 now = length(v), then = length(next);
            const i64 cap = std::max(top * fps, now);
            if (then > cap && then > now)
                next = {next.x * cap / then, next.y * cap / then, next.z * cap / then};
            v = next;
        } else if (numbers_.reverse_fraction > 0) {
            spool_level_ = 0;
            const i64 along = mul30(v.x, nose.x) + mul30(v.y, nose.y) + mul30(v.z, nose.z);
            const i64 back = std::min(along, limit * numbers_.reverse_fraction / 1000);
            if (back > 0)
                v = {v.x - mul30(back, nose.x), v.y - mul30(back, nose.y),
                     v.z - mul30(back, nose.z)};
        }
    }
    // The thrusters' push: the velocity along each axis worked changes by the push, up to the
    // thrusters' top speed (a speed already past it is not changed by pushing the same way).
    for (const auto& t : thrusters)
        if (t.push != 0) {
            const i64 cap = (numbers_.thruster_top > 0 ? i64{numbers_.thruster_top} : top) * fps;
            const i64 along = mul30(v.x, t.axis.x) + mul30(v.y, t.axis.y) + mul30(v.z, t.axis.z);
            const i64 next = t.push > 0 ? std::min(along + t.push, std::max(cap, along))
                                        : std::max(along + t.push, std::min(-cap, along));
            const i64 change = next - along;
            v = {v.x + mul30(change, t.axis.x), v.y + mul30(change, t.axis.y),
                 v.z + mul30(change, t.axis.z)};
            if (fading)
                burst_ = {burst_.x + mul30(change, t.axis.x), burst_.y + mul30(change, t.axis.y),
                          burst_.z + mul30(change, t.axis.z)};
        }
    if (!engaged && !thrusting) {
        // (No engines at work: the velocity decays as a drift does, by the larger of the two
        // without power.)
        vec held{narrow(v.x), narrow(v.y), narrow(v.z)};
        shrink(held, o.drift_frac,
               o.top_speed <= 0 ? std::max(numbers_.drift_decay, numbers_.unpowered_drift_decay)
                                : numbers_.drift_decay);
        v = widen(held);
    }
    split_velocity(o, v);
}

/// The speed along the nose, forward and to the nearest whole speed; the rest is the drift (motion
/// backward, or sideways, is all drift).
void wide_world::split_velocity(body& o, const vec64& v) {
    const i64 fps = to_fine_speed(1);
    const vec64 nose{o.facing[1], o.facing[4], o.facing[7]};
    const i64 along = mul30(v.x, nose.x) + mul30(v.y, nose.y) + mul30(v.z, nose.z);
    const i64 speed = along > 0 ? (along + fps / 2) / fps : 0;
    const i64 sp = speed * fps;
    o.speed = narrow(speed);
    o.drift = {narrow(v.x - mul30(sp, nose.x)), narrow(v.y - mul30(sp, nose.y)),
               narrow(v.z - mul30(sp, nose.z))};
}

bool wide_world::ship_by_thrust(int index) const {
    if (index < 2 || index >= count)
        return false;
    const auto& o = bodies[static_cast<std::size_t>(index)];
    return o.thrust_flight != 0 && o.category == 5 && (o.owner & 0x80) == 0 && o.accel > 0 &&
           o.top_speed > 0;
}

/// A fleet's ship that flies by thrust: its velocity moves toward its nose times the speed asked
/// for (held to the top speed; backward when the speed asked for is below 0) by at most `accel`
/// speed units, whatever the direction, as the player's does with the flight assist on.
void wide_world::thrust_ship_toward(body& ship) {
    const i64 fps = to_fine_speed(1);
    const i64 top = ship.top_speed;
    const i64 want = std::clamp<i64>(ship.want_speed, -top, top) * fps;
    const vec64 goal{mul30(want, ship.facing[1]), mul30(want, ship.facing[4]),
                     mul30(want, ship.facing[7])};
    vec64 v = widen(ship.drift);
    const vec64 gap{goal.x - v.x, goal.y - v.y, goal.z - v.z};
    const i64 reach = static_cast<i64>(ship.accel) * fps;
    const i64 len = length(gap);
    if (len <= reach) {
        v = goal;
        ship.drift_frac = {}; // (the velocity is the goal's, whole)
    } else {
        v = {v.x + gap.x * reach / len, v.y + gap.y * reach / len, v.z + gap.z * reach / len};
    }
    split_velocity(ship, v);
}

/// The body as the contact library sees it: its velocity (the nose's and the drift), its spin, its
/// mass and where it is.
motion motion_of(const body& o, const shape& s, i32 mass, i32 fine_per_speed) {
    motion m;
    const i64 sp = static_cast<i64>(o.speed) * fine_per_speed;
    m.velocity = {narrow(mul30(sp, o.facing[1]) + o.drift.x),
                  narrow(mul30(sp, o.facing[4]) + o.drift.y),
                  narrow(mul30(sp, o.facing[7]) + o.drift.z)};
    m.spin = o.spin;
    m.mass = mass;
    m.gyration = std::clamp<i64>(s.gyration, 1, i64{1} << 26);
    m.centre_of_mass = s.centre_of_mass;
    m.gyration2 = s.gyration2;
    m.where = {o.at, o.facing};
    return m;
}

/// A bump of the bodies `ia` below `ib` where `o` says they overlap: the push apart, the change of
/// drift and spin, and, once in `bump_rest_frames` for the pair, the damage and the cue.
void wide_world::bump(int ia, int ib, const overlap& o) {
    auto& a = bodies[static_cast<std::size_t>(ia)];
    auto& b = bodies[static_cast<std::size_t>(ib)];
    const auto n = contact_numbers_of();
    const i32 fine_per_speed = to_fine_speed(1);
    const i32 mass_a = mass_of(ia), mass_b = mass_of(ib);
    auto ma = motion_of(a, shape_of_body(ia), mass_a, fine_per_speed);
    auto mb = motion_of(b, shape_of_body(ib), mass_b, fine_per_speed);
    // (Where the bodies touch, if the pack asks for more than the one point.)
    manifold points;
    if (n.rigid && numbers_.contact_points > 1)
        points = contact_manifold(shape_of_body(ia), pose_of(ia), shape_of_body(ib), pose_of(ib), o,
                                  numbers_.contact_points);
    // The first impulse acts at the point of the patch nearest the two centres of mass (nearer
    // the one that turns more easily): a support under a body's centre of mass does not turn it.
    overlap contact = o;
    if (points.count > 1) {
        const auto centre_of = [&](const body& x, const shape& sh) {
            const vec64 c = rotate(x.facing, widen(sh.centre_of_mass));
            return vec64{x.at.x + c.x, x.at.y + c.y, x.at.z + c.z};
        };
        const auto& sa = shape_of_body(ia);
        const auto& sb = shape_of_body(ib);
        const vec64 ca = centre_of(a, sa), cb = centre_of(b, sb);
        // The share of the way from `a`'s centre to `b`'s that is `a`'s: its moment of inertia
        // over the sum of both (so the point lies nearer the body with the smaller moment, the one
        // that turns more easily).
        const auto moment = [](i32 mass, const shape& sh) {
            return static_cast<i64>(mass) *
                   std::max<i64>(1, (sh.gyration2.x + sh.gyration2.y + sh.gyration2.z) >> 24);
        };
        const i64 ia_moment = moment(mass_a, sa), ib_moment = moment(mass_b, sb);
        const i64 share = ia_moment * 65536 / (ia_moment + ib_moment);
        const vec target{narrow(ca.x + (cb.x - ca.x) * share / 65536),
                         narrow(ca.y + (cb.y - ca.y) * share / 65536),
                         narrow(ca.z + (cb.z - ca.z) * share / 65536)};
        contact.point = patch_point(points, o.normal, target);
    }
    if (n.rigid) {
        // What each is asked to turn by carries its contact point too (the frame's plan).
        for (const auto& [m, i] : {std::pair{&ma, ia}, std::pair{&mb, ib}}) {
            if (static_cast<std::size_t>(i) >= plans_.size())
                continue;
            const auto& p = plans_[static_cast<std::size_t>(i)];
            const auto held = [](std::int64_t v) {
                return static_cast<std::int32_t>(
                    std::clamp<std::int64_t>(v, -0x7FFFFFFF, 0x7FFFFFFF));
            };
            m->asked = {held(p.ask_pitch), held(p.ask_roll), held(p.ask_yaw)};
            m->asked_about_centre = numbers_.spin_about_centre >= 2;
        }
    }
    const auto r = resolve(contact, ma, mb, n);
    dirty_[static_cast<std::size_t>(ia)] = dirty_[static_cast<std::size_t>(ib)] = 1;
    auto drifted = [](body& x, const vec& dv) {
        x.drift = {narrow(static_cast<i64>(x.drift.x) + dv.x),
                   narrow(static_cast<i64>(x.drift.y) + dv.y),
                   narrow(static_cast<i64>(x.drift.z) + dv.z)};
    };
    auto spun = [&](body& x, const vec& ds) {
        const i64 cap = static_cast<i64>(n.spin_cap);
        x.spin = {narrow(clamp_to(static_cast<i64>(x.spin.x) + ds.x, cap)),
                  narrow(clamp_to(static_cast<i64>(x.spin.y) + ds.y, cap)),
                  narrow(clamp_to(static_cast<i64>(x.spin.z) + ds.z, cap))};
    };
    drifted(a, r.dv_a);
    drifted(b, r.dv_b);
    spun(a, r.dspin_a);
    spun(b, r.dspin_b);
    // (What the further points of a patch cost, in damage points: the energy their impulses take
    // out.)
    int extra_damage = 0;
    if (points.count > 1)
        extra_damage = bump_extra(ia, ib, o, points);
    a.at = held_in_world(plus(widen(a.at), widen(r.push_a)));
    b.at = held_in_world(plus(widen(b.at), widen(r.push_b)));
    if (r.impulse <= 0 && !r.scrape)
        return;
    const bool closing_now = r.impulse > 0;
    // How hard, 0 to 255: the closing speed against twice the reference speed of a ram.
    const i64 closing_units = r.closing / std::max(1, fine_per_speed);
    const auto strength = static_cast<i32>(std::min<i64>(
        255, closing_units * 255 / std::max<i64>(1, 2 * std::max(1, numbers_.damage_ref_speed))));
    bool damaging = false;
    // Whether the screen is told of this bump (the sound and the cue): the first of a pair's
    // window, or a ram that costs where the window's earlier bumps cost nothing.
    bool announce = false;
    if (closing_now) {
        ++bumps;
        auto found = std::find_if(rests_.begin(), rests_.end(),
                                  [&](const rest& e) { return e.a == ia && e.b == ib; });
        // A pair's window (`bump_rest_frames`) opens with its first closing bump and keeps it
        // from sounding again; what a ram costs is paid once in a window as well, but only a ram
        // that costs something uses it up (a touch at a crawl costs nothing and leaves the
        // window's cost for a ram that follows).
        if (found == rests_.end()) {
            rests_.push_back({ia, ib, std::max(1, numbers_.bump_rest_frames), false});
            found = rests_.end() - 1;
            announce = true;
        }
        if (!found->costly) {
            const int dmg = n.damage_energy ? std::min(ram_damage_lost(r, n) + extra_damage,
                                                       std::max(0, n.damage_cap))
                                            : ram_damage(r.closing, mass_a, mass_b, n);
            if (dmg > 0) {
                found->costly = true;
                found->left = std::max(1, numbers_.bump_rest_frames);
                announce = true;
                damaging = true;
                ram_damage_[static_cast<std::size_t>(ia)] += dmg;
                ram_damage_[static_cast<std::size_t>(ib)] += dmg;
                // The player's ship takes it through its shields, from the side it was struck.
                const int ship = ia == 0 ? ia : (ib == 0 ? ib : -1);
                // (What the ram did to the others is told here; the player's ship tells its own
                // through `hit_player`.)
                for (const int hurt : {ia, ib}) {
                    if (hurt == 0 || hurt == 1)
                        continue;
                    record_strike(combat::strike::weapon::ram, combat::strike::result::hull, hurt,
                                  hurt == ia ? ib : ia, o.point, dmg,
                                  hurt == ia ? o.box_a : o.box_b);
                }
                if (ship >= 0) {
                    const int other = ship == ia ? ib : ia;
                    const auto before = events.size();
                    cause_ = {true,    combat::strike::weapon::ram,
                              other,   ship == ia ? o.box_a : o.box_b,
                              o.point, {},
                              true};
                    hit_player(dmg, aim_at(ship, other).yaw_error);
                    cause_ = {};
                    for (auto k = before; k < events.size(); ++k)
                        if (events[k].what == event::kind::player_hit)
                            emit(event::kind::rammed);
                }
            }
        }
        if (ia == 0 || ib == 0) {
            bumped_by = ia == 0 ? ib : ia;
            bumped_frames = 0;
        }
    }
    auto note = [&](body& x, int other, const vec& normal) {
        x.last_bump.strength = strength;
        x.last_bump.other = other;
        x.last_bump.scrape = r.scrape;
        x.last_bump.damaging = damaging || (x.last_bump.frames >= 0 &&
                                            x.last_bump.frames < numbers_.bump_rest_frames &&
                                            x.last_bump.damaging && x.last_bump.other == other);
        x.last_bump.normal = normal;
        x.last_bump.frames = 0;
    };
    if (announce && numbers_.debris_most > 0 &&
        (damaging || (numbers_.heavy_impulse > 0 && r.impulse > numbers_.heavy_impulse))) {
        // Harder bumps throw more, 1 to `debris_most` pieces.
        const int pieces = 1 + (numbers_.debris_most - 1) * strength / 255;
        spray_.push_back({o.point, motion_of(a, shape_of_body(ia), mass_a, fine_per_speed).velocity,
                          motion_of(b, shape_of_body(ib), mass_b, fine_per_speed).velocity,
                          pieces});
    }
    note(a, ib, o.normal);
    note(b, ia, {-o.normal.x, -o.normal.y, -o.normal.z});
    // What the screen of what is being flown feels.
    for (const int flown : {ia, ib}) {
        if (flown != viewpoint)
            continue;
        const int other = flown == ia ? ib : ia;
        if (announce) {
            emit(event::kind::bumped);
            const bool heavy = numbers_.heavy_sound >= 0 && r.impulse > numbers_.heavy_impulse;
            // (A sound of -1 is none: nothing is said.)
            const int sound = heavy ? numbers_.heavy_sound : numbers_.bump_sound;
            if (sound >= 0)
                emit(event::kind::sound, sound);
        }
        emit(event::kind::impact,
             strength | (r.scrape ? 0x100 : 0) |
                 (bodies[static_cast<std::size_t>(flown)].last_bump.damaging ? 0x200 : 0) |
                 (announce ? 0x400 : 0));
        combat::impact blow;
        blow.object = flown;
        blow.other = other;
        blow.strength = static_cast<int>(closing_units);
        const auto local =
            unrotate(bodies[static_cast<std::size_t>(flown)].facing,
                     widen(flown == ia ? vec{-o.normal.x, -o.normal.y, -o.normal.z} : o.normal));
        // (The blow came from where the other body is: against the push.)
        blow.direction = {narrow(local.x), narrow(local.y), narrow(local.z)};
        impacts.push_back(blow);
    }
}

/// The further points of a bump that touches at more than one: the points after the first (which
/// `bump` has dealt with), each an impulse of its own with the velocities and spins the earlier
/// ones left, in three rounds over all the points (the first point comes again from the second
/// round). They restore nothing (the restitution is 0): a point that is still closing is stopped,
/// one that is parting is left, so that a pair never gains energy from them. No push or sound:
/// those are the first point's. The damage points of the energy their impulses take out (with
/// `damage_by_energy`, else 0) are given back for the bump to add to the first point's, so that a
/// ram that lands on a patch costs what all its impulses took out, not only the first's.
int wide_world::bump_extra(int ia, int ib, const overlap& o, const manifold& points) {
    auto& a = bodies[static_cast<std::size_t>(ia)];
    auto& b = bodies[static_cast<std::size_t>(ib)];
    const auto pack = contact_numbers_of();
    auto n = pack;
    n.restitution = 0;
    const i32 fine_per_speed = to_fine_speed(1);
    const i32 mass_a = mass_of(ia), mass_b = mass_of(ib);
    const i64 cap = static_cast<i64>(n.spin_cap);
    i64 damage = 0;
    const auto motion_for = [&](const body& x, int index, i32 mass) {
        auto m = motion_of(x, shape_of_body(index), mass, fine_per_speed);
        if (static_cast<std::size_t>(index) < plans_.size()) {
            const auto& p = plans_[static_cast<std::size_t>(index)];
            const auto held = [](std::int64_t v) {
                return static_cast<std::int32_t>(
                    std::clamp<std::int64_t>(v, -0x7FFFFFFF, 0x7FFFFFFF));
            };
            m.asked = {held(p.ask_pitch), held(p.ask_roll), held(p.ask_yaw)};
            m.asked_about_centre = numbers_.spin_about_centre >= 2;
        }
        return m;
    };
    const auto drifted = [](body& x, const vec& dv) {
        x.drift = {narrow(static_cast<i64>(x.drift.x) + dv.x),
                   narrow(static_cast<i64>(x.drift.y) + dv.y),
                   narrow(static_cast<i64>(x.drift.z) + dv.z)};
    };
    const auto spun = [&](body& x, const vec& ds) {
        x.spin = {narrow(clamp_to(static_cast<i64>(x.spin.x) + ds.x, cap)),
                  narrow(clamp_to(static_cast<i64>(x.spin.y) + ds.y, cap)),
                  narrow(clamp_to(static_cast<i64>(x.spin.z) + ds.z, cap))};
    };
    for (int round = 0; round < 3; ++round)
        for (int k = round == 0 ? 1 : 0; k < points.count; ++k) {
            overlap here = o;
            here.point = points.points[static_cast<std::size_t>(k)];
            const auto r = resolve(here, motion_for(a, ia, mass_a), motion_for(b, ib, mass_b), n);
            // (A point closing by less than half a speed unit is at rest against the other: the
            // rounding of the first impulse leaves that much, and a long lever arm would turn it
            // into a spin.)
            if (r.impulse <= 0 || r.closing < fine_per_speed / 2)
                continue;
            if (n.damage_energy)
                damage += ram_damage_lost(r, pack, 0);
            drifted(a, r.dv_a);
            drifted(b, r.dv_b);
            spun(a, r.dspin_a);
            spun(b, r.dspin_b);
        }
    return static_cast<int>(std::min<i64>(damage, std::max(0, n.damage_cap)));
}

/// The debris the frame's bumps threw off: each piece is a spark (a body of state 0x8001 in the
/// pack's `debris_model`) at the contact point, flying with the velocity of one of the two bodies
/// (the pieces take them in turn, the first piece the lower index's) and a spread of up to
/// `debris_speed` on each axis. Per piece, in this order, the fight's generator is drawn for: the
/// spread on x, y and z, the life (`debris_life` plus or minus 5, at least 1) and the three angles
/// of its attitude. Pieces go only into free places, and only while at least 8 places are left
/// free after them: a ship's place is never taken.
void wide_world::spawn_debris() {
    if (spray_.empty())
        return;
    constexpr int reserve = 8;
    const i64 reach = to_fine_speed(numbers_.debris_speed);
    for (const auto& s : spray_) {
        for (int k = 0; k < s.pieces; ++k) {
            int free_places = 0;
            for (int i = 0; i < capacity(); ++i)
                free_places += bodies[static_cast<std::size_t>(i)].state() == 0;
            if (free_places <= reserve)
                break;
            const int n = allocate();
            if (n < 0)
                break;
            auto& d = bodies[static_cast<std::size_t>(n)];
            const vec& base = (k & 1) ? s.velocity_b : s.velocity_a;
            auto spread = [&](i32 v) {
                const i64 r = static_cast<i64>(env_.rng->next15()) - 0x4000;
                return narrow(static_cast<i64>(v) + r * reach / 0x4000);
            };
            d.drift = {spread(base.x), spread(base.y), spread(base.z)};
            // (One more than the life: the frame that makes a spark counts one off it, so that it
            // is seen for its whole life, a life of 1 as well.)
            d.timer = std::max(1, numbers_.debris_life - 5 + env_.rng->below(11)) + 1;
            const auto h = static_cast<angle>(env_.rng->next15() << 1) << 16;
            const auto p = static_cast<angle>(env_.rng->next15() << 1) << 16;
            const auto r = static_cast<angle>(env_.rng->next15() << 1) << 16;
            d.set_state(0x8001);
            d.model = static_cast<std::uint16_t>(numbers_.debris_model);
            d.speed = 0;
            d.set_angles(h, p, r);
            d.at = d.previous = s.at;
        }
    }
    spray_.clear();
}

/// Damage to a ship or craft (not the player's ship): it may be destroyed.
void wide_world::wound(int index, std::int32_t amount) {
    auto& other = bodies[static_cast<std::size_t>(index)];
    other.damage_taken += amount;
    const i64 limit = static_cast<i64>(other.hull) * env_.numbers.damage_per_hull;
    const bool gone = limit <= other.damage_taken;
    if (gone && index == viewpoint) {
        other.owner |= 0x80;
        other.timer = env_.frame_ticks;
        other.flash = static_cast<std::uint8_t>(env_.frame_ticks);
    } else if (gone) {
        explode(index);
        emit_destroyed(index);
        if (other.category != 7)
            remove(index);
        else
            other.owner |= 0x80;
    }
}

/// After part `k` of `parts` has turned the attitude of `o`, moves its origin so that its centre of
/// mass stays where the turn that pivots about the centre (the spin; with `spin_about_centre` 2,
/// all of it) would leave it: the centre of mass is the origin plus the shape's centre turned with
/// the attitude, so the origin takes the difference of that offset at the attitude the turn that
/// pivots about the origin would have reached and at the attitude reached. The offset of each part
/// is worked out afresh from the start of the frame and only its change is applied, so the parts
/// add up to exactly the frame's shift (the rounding of one part is not carried to the next).
void wide_world::keep_centre(body& o, plan& p, const shape& s, int k, int parts) {
    const mat reference =
        numbers_.spin_about_centre >= 2
            ? p.start
            : orthonormal(turned(p.start, share_of(p.ask_yaw, k, parts),
                                 share_of(p.ask_pitch, k, parts), share_of(p.ask_roll, k, parts)));
    const vec64 c = widen(s.centre_of_mass);
    const vec64 was = rotate(reference, c), now = rotate(o.facing, c);
    const vec64 total{was.x - now.x, was.y - now.y, was.z - now.z};
    o.at = held_in_world(plus(
        widen(o.at), vec64{total.x - p.shifted.x, total.y - p.shifted.y, total.z - p.shifted.z}));
    p.shifted = total;
}

/// With `gyro_terms`: the spin of the body at `index` precesses over the frame about to be moved
/// (see `precess`): the frame's turn is what was asked of it and the mean of the spin over the
/// frame, made together as one turn about their sum, and the spin it ends with is kept in the plan
/// for `end_precession`. A body whose shape has the same radius of gyration about every axis, or
/// that spins about one axis alone, is left as it was.
void wide_world::begin_precession(int index, plan& p) {
    auto& o = bodies[static_cast<std::size_t>(index)];
    const auto result = precess(shape_of_body(index).gyration2, o.spin, o.spin_frac);
    if (!result.done)
        return;
    p.gyro = true;
    p.spin_from = o.spin;
    p.spin_to = result.spin;
    p.frac_to = result.fraction;
    const i64 yaw = clamp_to(p.ask_yaw + result.mid.z, 0x7FFFFFFF);
    const i64 pitch = clamp_to(p.ask_pitch + result.mid.x, 0x7FFFFFFF);
    const i64 roll = clamp_to(p.ask_roll + result.mid.y, 0x7FFFFFFF);
    p.yaw = yaw, p.pitch = pitch, p.roll = roll;
    p.turn = {pitch, roll, -yaw};
    p.turns = yaw != 0 || pitch != 0 || roll != 0;
}

/// The spin a precessing body ends the frame with: the change the precession made, added to the
/// spin it has now (a bump in the frame has changed that), held to the spin cap (which only takes
/// energy away), and the part below the whole units kept.
void wide_world::end_precession(body& o, const plan& p) {
    const i64 cap = static_cast<i64>(contact_numbers_of().spin_cap);
    vec frac = p.frac_to;
    const auto settle = [&](i32 now, i32 from, i32 to, i32& fraction) -> i32 {
        const i64 sum = static_cast<i64>(now) + to - from;
        if (cap > 0 && abs64(sum) > cap) {
            fraction = 0;
            return narrow(clamp_to(sum, cap));
        }
        return narrow(clamp_to(sum, 0x7FFFFFFF));
    };
    o.spin = {settle(o.spin.x, p.spin_from.x, p.spin_to.x, frac.x),
              settle(o.spin.y, p.spin_from.y, p.spin_to.y, frac.y),
              settle(o.spin.z, p.spin_from.z, p.spin_to.z, frac.z)};
    o.spin_frac = frac;
}

/// Everything moves one frame: the turn and the travel of each body are cut into parts, and after
/// each part the bodies that touch are bumped apart.
void wide_world::move_all() {
    plans_.assign(static_cast<std::size_t>(count), plan{});
    auto& plans = plans_;
    shape_ptr_.assign(static_cast<std::size_t>(count), nullptr);
    part_at_.resize(static_cast<std::size_t>(count));
    dirty_.assign(static_cast<std::size_t>(count), 0);
    ram_damage_.assign(static_cast<std::size_t>(capacity()), 0);
    const int ticks = std::max(1, env_.frame_ticks);
    const i64 fine_per_speed = to_fine_speed(1);

    // 0. A ship that flies by thrust has its velocity held whole in its drift for the frame (its
    // turns then leave it alone); the end of the frame puts it back as a speed and a drift.
    const bool thrust_ship = thrust_flown();
    advance_thruster_levels(thrust_ship);
    advance_craft_levels();
    if (thrust_ship) {
        auto& o = bodies[0];
        o.drift = velocity_of(o);
        o.speed = 0;
    }
    // (The same for each ship of a fleet that flies by thrust.)
    for (int i = 2; i < count; ++i)
        if (ship_by_thrust(i)) {
            auto& o = bodies[static_cast<std::size_t>(i)];
            o.drift = velocity_of(o);
            o.speed = 0;
        }
    if (scenery_ > 0 || !sky_.empty())
        turn_scenery();
    if (numbers_.gravity_constant > 0)
        pull_by_gravity();

    // 1. What each body is asked to do this frame.
    for (int i = 0; i < count; ++i) {
        auto& o = bodies[static_cast<std::size_t>(i)];
        auto& p = plans[static_cast<std::size_t>(i)];
        if (o.state() == 0 || o.category == 7 || o.category == 8)
            continue;
        p.moves = true;
        o.previous = o.at;
        p.start = o.facing;
        const i64 rate = abs64(o.turn_rate);
        // (Pushed out of its bay: no drive, no steering. What a craft is asked to turn by is left
        // as it is, to be turned by when the push ends.)
        const bool pushed = o.eject > 0;
        const i32 yaw16 = pushed ? 0 : static_cast<i32>(clamp_to(o.want_yaw, rate) / ticks);
        const i32 pitch16 = pushed ? 0 : static_cast<i32>(clamp_to(o.want_pitch, rate) / ticks);
        o.want_yaw -= yaw16;
        o.want_pitch -= pitch16;
        auto& asked = asked_[static_cast<std::size_t>(i)];
        if (o.recall != 0)
            asked = {}; // (the pilot's stick is not heard by a craft that flies itself home)
        if (pushed) {
            o.speed = 0;
            asked = {};
        }
        const i64 yaw_total = static_cast<i64>(yaw16) + asked.yaw;
        const i64 pitch_total = static_cast<i64>(pitch16) + asked.pitch;
        i64 roll_total = asked.roll;
        asked = {};
        // The bank: the roll eases toward the gain times the yaw turned, held to the limit.
        if (o.bank_gain != 0 || o.bank != 0) {
            const i64 limit = std::abs(o.bank_limit);
            const i64 want = clamp_to(static_cast<i64>(o.bank_gain) * yaw_total, limit);
            const i64 gap = want - o.bank;
            i64 change = gap / 8;
            if (change == 0)
                change = gap > 0 ? 1 : (gap < 0 ? -1 : 0);
            o.bank = static_cast<i32>(o.bank + change);
            roll_total += change;
        }
        // The roll thrusters add to the player's spin about its nose, up to the spin cap.
        if (i == 0 && numbers_.thruster_roll > 0 && player_throttle >= 0 && thrust_ship &&
            thruster_share(3, player_thrusters.roll) != 0) {
            i64 torque = static_cast<i64>(numbers_.thruster_roll) << 12;
            if (numbers_.thrust_power_ref > 0) {
                const i64 full = as_top_speed(numbers_.thrust_power_ref);
                torque = torque * std::clamp<i64>(powered_top(), 0, full) / full;
            }
            const i64 cap = static_cast<i64>(contact_numbers_of().spin_cap);
            const i64 now = o.spin.y;
            const i64 push = thruster_share(3, player_thrusters.roll) * torque /
                             std::max(1, numbers_.thruster_ramp);
            o.spin.y = narrow(push > 0 ? std::min(now + push, std::max(cap, now))
                                       : std::max(now + push, std::min(-cap, now)));
        }
        // The flown craft's roll thrusters, the same way (no power cells to scale them).
        if (craft_thrusters_work(i) && numbers_.craft_thruster_roll > 0 && !pushed) {
            const i64 share = numbers_.thruster_ramp <= 0 ? std::clamp(craft_thrusters.roll, -1, 1)
                                                          : craft_level_[3];
            if (share != 0) {
                const i64 torque = static_cast<i64>(numbers_.craft_thruster_roll) << 12;
                const i64 cap = static_cast<i64>(contact_numbers_of().spin_cap);
                const i64 now = o.spin.y;
                const i64 push = share * torque / std::max(1, numbers_.thruster_ramp);
                o.spin.y = narrow(push > 0 ? std::min(now + push, std::max(cap, now))
                                           : std::max(now + push, std::min(-cap, now)));
            }
        }
        auto angle_of = [&](i64 units16, i32 spin_part) {
            return clamp_to(units16 * to_angle + spin_part, 0x7FFFFFFF);
        };
        p.yaw = angle_of(yaw_total, o.spin.z);
        p.pitch = angle_of(pitch_total, o.spin.x);
        p.roll = angle_of(roll_total, o.spin.y);
        p.turns = p.yaw != 0 || p.pitch != 0 || p.roll != 0;
        p.ask_yaw = angle_of(yaw_total, 0);
        p.ask_pitch = angle_of(pitch_total, 0);
        p.ask_roll = angle_of(roll_total, 0);
        if (numbers_.gyro_terms != 0 && (o.category == 3 || o.category == 5 || o.category == 6))
            begin_precession(i, p);
        p.linear = abs64(static_cast<i64>(o.speed) * fine_per_speed) + length(widen(o.drift));
        if (p.turns && !(o.category == 1 || o.category == 2)) {
            const i64 sum =
                std::min<i64>(0x7FFFFFFF, abs64(p.yaw) + abs64(p.pitch) + abs64(p.roll));
            const auto& shape = shape_of_body(i);
            i64 reach = shape.bound;
            if (numbers_.spin_about_centre != 0) {
                // The body turns about its centre of mass and its origin takes the difference
                // (`keep_centre`): the origin travels by up to the turn of the centre's arm, and
                // the farthest point is as far from the centre of mass as the bound and the arm.
                const i64 arm = length(widen(shape.centre_of_mass));
                p.linear += tip_travel(static_cast<angle>(sum), arm);
                reach += arm;
            }
            p.tip = tip_travel(static_cast<angle>(sum), reach);
        }
    }

    // 2. How many parts: enough that the fastest closing pair of near bodies moves by half of the
    // thinner one's thinnest side at most in a part.
    auto& solid = solid_;
    solid.clear();
    for (int i = 0; i < count; ++i)
        if (plans[static_cast<std::size_t>(i)].moves &&
            (bodies[static_cast<std::size_t>(i)].category == 3 ||
             bodies[static_cast<std::size_t>(i)].category == 5 ||
             bodies[static_cast<std::size_t>(i)].category == 6)) {
            solid.push_back(i);
            shape_ptr_[static_cast<std::size_t>(i)] = &shape_of_body(i);
        }
    near_.assign(static_cast<std::size_t>(count) * static_cast<std::size_t>(count), 0);
    deep_.clear();
    int parts = 1;
    for (std::size_t x = 0; x < solid.size(); ++x)
        for (std::size_t y = x + 1; y < solid.size(); ++y) {
            const int a = solid[x], b = solid[y];
            if (!may_touch(a, b))
                continue;
            const auto& pa = plans[static_cast<std::size_t>(a)];
            const auto& pb = plans[static_cast<std::size_t>(b)];
            const auto& sa = *shape_ptr_[static_cast<std::size_t>(a)];
            const auto& sb = *shape_ptr_[static_cast<std::size_t>(b)];
            const i64 travel = pa.linear + pb.linear + pa.tip + pb.tip;
            // (A travel past the margin the test takes counts as near.)
            if (travel <= (i64{1} << 28) && !is_near(sa, pose_of(a), sb, pose_of(b), travel))
                continue;
            near_[static_cast<std::size_t>(a) * static_cast<std::size_t>(count) +
                  static_cast<std::size_t>(b)] = 1;
            const i64 thin = std::min(sa.thin, sb.thin);
            const int cap = std::max(1, numbers_.substeps_most);
            parts = std::max(parts, substeps(travel, thin, cap));
            // A pair that needs more than the cap is also tested between the parts (below).
            const int need = substeps(travel, thin, std::max(cap, numbers_.pair_steps_most));
            if (need > cap)
                deep_.push_back({a, b, need});
        }
    // A body against a hull of scenery: enough parts that it does not pass through a box of it.
    for (const auto& [index, extra] : extras_) {
        if (!extra.hull)
            continue;
        const auto& ark = bodies[static_cast<std::size_t>(index)];
        const pose where{ark.at, ark.facing};
        for (const int i : solid) {
            const auto& p = plans[static_cast<std::size_t>(i)];
            const auto& si = *shape_ptr_[static_cast<std::size_t>(i)];
            const i64 travel = p.linear + p.tip;
            if (travel <= (i64{1} << 28) && !is_near(si, pose_of(i), *extra.hull, where, travel))
                continue;
            parts = std::max(parts, substeps(travel, std::min(si.thin, extra.hull->thin),
                                             std::max(1, numbers_.substeps_most)));
        }
    }
    parts_last = parts;
    // The pairs that need more than the parts give: how many places to test in each part.
    in_deep_.assign(static_cast<std::size_t>(count), 0);
    for (auto& d : deep_) {
        d.per_part = (d.per_part + parts - 1) / parts;
        in_deep_[static_cast<std::size_t>(d.a)] = in_deep_[static_cast<std::size_t>(d.b)] = 1;
    }

    // 3. The parts of the frame.
    for (int k = 1; k <= parts; ++k) {
        for (int i = 0; i < count; ++i) {
            auto& p = plans[static_cast<std::size_t>(i)];
            if (!p.moves)
                continue;
            auto& o = bodies[static_cast<std::size_t>(i)];
            if (in_deep_[static_cast<std::size_t>(i)]) {
                part_at_[static_cast<std::size_t>(i)] = o.at;
            }
            const i64 sp = static_cast<i64>(o.speed) * fine_per_speed;
            // The velocity now: along the nose as it points at the start of this part, and the
            // drift.
            const vec64 v{mul30(sp, o.facing[1]) + o.drift.x, mul30(sp, o.facing[4]) + o.drift.y,
                          mul30(sp, o.facing[7]) + o.drift.z};
            p.acc = plus(p.acc, v);
            const vec64 emitted{divide(p.acc.x, parts), divide(p.acc.y, parts),
                                divide(p.acc.z, parts)};
            const vec64 step{emitted.x - p.emitted.x, emitted.y - p.emitted.y,
                             emitted.z - p.emitted.z};
            p.emitted = emitted;
            o.at = held_in_world(plus(widen(o.at), step));
            if (p.turns) {
                o.facing = p.gyro ? orthonormal(rotated_by(p.start, part_of(p.turn, k, parts)))
                                  : orthonormal(turned(p.start, share_of(p.yaw, k, parts),
                                                       share_of(p.pitch, k, parts),
                                                       share_of(p.roll, k, parts)));
                if (numbers_.spin_about_centre != 0 && shape_ptr_[static_cast<std::size_t>(i)])
                    keep_centre(o, p, *shape_ptr_[static_cast<std::size_t>(i)], k, parts);
            }
        }
        if (!deep_.empty())
            test_between(k, parts);
        run_contacts(solid);
        if (scenery_ > 0)
            keep_out_of_scenery();
    }
    if (!extras_.empty())
        check_docks();

    // 4. Damage the parts of the frame did to ships and craft.
    for (int i = 1; i < count; ++i) {
        const i32 amount = ram_damage_[static_cast<std::size_t>(i)];
        if (amount > 0 && bodies[static_cast<std::size_t>(i)].state() != 0)
            wound(i, amount);
    }

    // 5. What is left of the frame: thrust against the drift, the spin dying away, the angles,
    // the length of the step, the parts of ships, the edge of the world.
    for (int i = 0; i < count; ++i) {
        auto& o = bodies[static_cast<std::size_t>(i)];
        if (o.state() == 0 || o.category == 7 || o.category == 8)
            continue;
        // (A body whose top speed is 0 cannot thrust at all: a ship meant to hold still, or a
        // craft whose engines are gone. It takes the larger of the two decays.)
        const bool thrusting = o.speed != 0 || o.want_speed != 0;
        const bool unpowered = o.top_speed <= 0;
        // (With `gravity_through_thrust` what pulls gave the body, its `fall` and the part below a
        // fine unit, is not the cancelling's or the decay's: they act on the rest of the drift.)
        const bool through = numbers_.gravity_through_thrust != 0;
        const vec fall = through ? o.fall : vec{};
        const vec frac = o.drift_frac;
        if (fall.x != 0 || fall.y != 0 || fall.z != 0)
            o.drift = {narrow(static_cast<i64>(o.drift.x) - fall.x),
                       narrow(static_cast<i64>(o.drift.y) - fall.y),
                       narrow(static_cast<i64>(o.drift.z) - fall.z)};
        // (The speed the flown craft's thrusters gave is out of the cancelling's reach.)
        const bool craft_pushed = craft_thrusters_work(i);
        if (craft_pushed)
            o.drift = {o.drift.x - craft_burst_.x, o.drift.y - craft_burst_.y,
                       o.drift.z - craft_burst_.z};
        if (i == 0 && thrust_ship) {
            // (The engines' work, or the decay when they do none: the pack's thrust cancelling
            // belongs to the speed-set flight.)
            thrust_player();
        } else if (ship_by_thrust(i)) {
            thrust_ship_toward(o);
        } else if (keeps_drift(o)) {
            // (a shot or blast that carries its launcher's or victim's velocity)
        } else if (thrusting) {
            shrink(o.drift, o.drift_frac, numbers_.thrust_cancel);
            // (What is left of a bay's push is in the drift the cancelling takes: it is not taken
            // back again below. With no cancelling the push is taken back as before.)
            if (o.eject == 0 && numbers_.thrust_cancel > 0)
                o.release_left = 0, o.release_push = {};
        } else if (unpowered)
            shrink(o.drift, o.drift_frac,
                   std::max(numbers_.drift_decay, numbers_.unpowered_drift_decay));
        else
            shrink(o.drift, o.drift_frac, numbers_.drift_decay);
        if (craft_pushed) {
            o.drift = {o.drift.x + craft_burst_.x, o.drift.y + craft_burst_.y,
                       o.drift.z + craft_burst_.z};
            thrust_craft(o);
        }
        if (through) {
            o.drift = {narrow(static_cast<i64>(o.drift.x) + fall.x),
                       narrow(static_cast<i64>(o.drift.y) + fall.y),
                       narrow(static_cast<i64>(o.drift.z) + fall.z)};
            o.drift_frac = frac;
        }
        if (static_cast<std::size_t>(i) < plans.size() && plans[static_cast<std::size_t>(i)].gyro)
            end_precession(o, plans[static_cast<std::size_t>(i)]);
        // (A decay of 0 frames is no decay: the spin stays, with its rate and axis.)
        const int decay = numbers_.spin_decay_frames;
        auto dying = [decay](i32 s) -> i32 {
            if (decay <= 0)
                return s;
            const i32 left = s - s / decay;
            return std::abs(left) < 64 ? 0 : left;
        };
        o.spin = {dying(o.spin.x), dying(o.spin.y), dying(o.spin.z)};
        // The attitude hold: each axis moves toward its aim by at most the torque, and stops there
        // (the aim is held to the spin cap, so the hold never raises a spin past it).
        if (const i32 torque = hold_torque_of(i); torque > 0) {
            const i64 cap = static_cast<i64>(contact_numbers_of().spin_cap);
            auto held = [&](i32 spin, i32 aim) -> i32 {
                const i64 gap = clamp_to(aim, cap) - spin;
                return spin + static_cast<i32>(clamp_to(gap, torque));
            };
            o.spin = {held(o.spin.x, o.spin_aim.x), held(o.spin.y, o.spin_aim.y),
                      held(o.spin.z, o.spin_aim.z)};
        }
        // (A spin that is gone has no fraction left: a body at rest does not precess on what the
        // decay, the hold or a cap left below the whole units.)
        if (o.spin.x == 0)
            o.spin_frac.x = 0;
        if (o.spin.y == 0)
            o.spin_frac.y = 0;
        if (o.spin.z == 0)
            o.spin_frac.z = 0;
        if (o.last_bump.frames >= 0 && o.last_bump.frames < 1000)
            ++o.last_bump.frames;
        if (plans.size() > static_cast<std::size_t>(i) && plans[static_cast<std::size_t>(i)].turns)
            o.set_facing(o.facing);
        o.step = narrow(length(minus(o.at, o.previous)) >> fine_shift);
        if (o.category == 3 && o.owner == 1 && i > 1 && o.grace > 0)
            --o.grace;
        if (o.release_left > 0 && o.eject == 0) {
            // The push is over: the craft's own engine takes its drift back, an equal share of
            // what is left each frame (the last takes all of it). This is not a reaction on the
            // tug: the push's momentum was given to the tug at the launch (`recoil_from`), and
            // the craft's engine is the craft's own, so nothing is given or taken again.
            const vec share{o.release_push.x / o.release_left, o.release_push.y / o.release_left,
                            o.release_push.z / o.release_left};
            o.release_push = {o.release_push.x - share.x, o.release_push.y - share.y,
                              o.release_push.z - share.z};
            o.drift = {o.drift.x - share.x, o.drift.y - share.y, o.drift.z - share.z};
            --o.release_left;
        }
        if (o.eject > 0 && --o.eject == 0 && i != viewpoint)
            o.speed =
                o.top_speed; // (the drive lights; a flown craft is brought up by the throttle)
    }
    settle_parts();
    for (int i = 0; i < count; ++i) {
        auto& o = bodies[static_cast<std::size_t>(i)];
        if (o.state() == 0 || o.category == 7 || o.category == 8)
            continue;
        if (abs64(o.at.x) > world_edge || abs64(o.at.y) > world_edge ||
            abs64(o.at.z) > world_edge) {
            if (i == 0) {
                ++o.set_downs; // (held at the edge: not a move to be drawn)
                o.at = {static_cast<i32>(clamp_to(o.at.x, world_edge)),
                        static_cast<i32>(clamp_to(o.at.y, world_edge)),
                        static_cast<i32>(clamp_to(o.at.z, world_edge))};
            } else {
                remove(i);
            }
        }
    }
}

/// The pairs that need more places to be tested than the frame has parts (their travel is more
/// than `substeps_most` parts of half their thinnest side) are tested at the places between the
/// ends of part `k` of `parts` as well, bodies as they are at `m` evenly spaced times of the part
/// (a place is the start of the part and the end's difference taken in proportion, an attitude is
/// the frame's turn taken in proportion). The first of those places where the pair overlaps is
/// where it is bumped: both bodies are put back there (so that the bump is where they met, with the
/// normal of the faces they met by, however fast they were going) and the rest of the part's motion
/// is lost to them. At most `pair_steps_most` places a frame are tested for a pair; a pair faster
/// than that can still pass through.
void wide_world::test_between(int k, int parts) {
    std::fill(dirty_part_.begin(), dirty_part_.end(), 0);
    dirty_part_.resize(static_cast<std::size_t>(count), 0);
    for (const auto& d : deep_) {
        const auto ia = static_cast<std::size_t>(d.a), ib = static_cast<std::size_t>(d.b);
        auto& a = bodies[ia];
        auto& b = bodies[ib];
        if (dirty_part_[ia] || dirty_part_[ib] || a.state() == 0 || b.state() == 0 ||
            !may_touch(d.a, d.b))
            continue;
        const auto& sa = *shape_ptr_[ia];
        const auto& sb = *shape_ptr_[ib];
        const int m = d.per_part;
        const auto place = [&](const body& o, std::size_t i, int j) {
            const vec from = part_at_[i];
            return vec{
                narrow(static_cast<i64>(from.x) + (static_cast<i64>(o.at.x) - from.x) * j / m),
                narrow(static_cast<i64>(from.y) + (static_cast<i64>(o.at.y) - from.y) * j / m),
                narrow(static_cast<i64>(from.z) + (static_cast<i64>(o.at.z) - from.z) * j / m)};
        };
        const auto turn_at = [&](const body& o, std::size_t i, int j) {
            const auto& p = plans_[i];
            if (!p.turns)
                return o.facing;
            const int at = (k - 1) * m + j, of = parts * m;
            if (p.gyro)
                return orthonormal(rotated_by(p.start, part_of(p.turn, at, of)));
            return orthonormal(turned(p.start, share_of(p.yaw, at, of), share_of(p.pitch, at, of),
                                      share_of(p.roll, at, of)));
        };
        for (int j = 1; j < m; ++j) {
            const pose pa{place(a, ia, j), turn_at(a, ia, j)};
            const pose pb{place(b, ib, j), turn_at(b, ib, j)};
            if (!is_near(sa, pa, sb, pb, 0))
                continue;
            const auto o = touch(sa, pa, sb, pb);
            if (!o.hit)
                continue;
            a.at = pa.at, a.facing = pa.facing;
            b.at = pb.at, b.facing = pb.facing;
            dirty_part_[ia] = dirty_part_[ib] = 1;
            bump(d.a, d.b, o);
            break;
        }
    }
}

/// The bodies that touch after a part of the frame are bumped, in index order, up to four passes
/// while any pair is still overlapping after being pushed. Only the pairs that could touch within
/// the frame (found when its parts were counted) are tested, and any pair of a body that a bump has
/// moved.
void wide_world::run_contacts(const std::vector<std::int32_t>& solid) {
    for (int pass = 0; pass < 4; ++pass) {
        bool any = false;
        for (std::size_t x = 0; x < solid.size(); ++x)
            for (std::size_t y = x + 1; y < solid.size(); ++y) {
                const int a = solid[x], b = solid[y];
                if (!near_[static_cast<std::size_t>(a) * static_cast<std::size_t>(count) +
                           static_cast<std::size_t>(b)] &&
                    !dirty_[static_cast<std::size_t>(a)] && !dirty_[static_cast<std::size_t>(b)])
                    continue;
                if (bodies[static_cast<std::size_t>(a)].state() == 0 ||
                    bodies[static_cast<std::size_t>(b)].state() == 0 || !may_touch(a, b))
                    continue;
                const auto& sa = *shape_ptr_[static_cast<std::size_t>(a)];
                const auto& sb = *shape_ptr_[static_cast<std::size_t>(b)];
                const auto pa = pose_of(a), pb = pose_of(b);
                if (!is_near(sa, pa, sb, pb, 0))
                    continue;
                const auto o = touch(sa, pa, sb, pb);
                if (!o.hit)
                    continue;
                any = true;
                bump(a, b, o);
            }
        if (!any)
            return;
    }
}

/// The part at `index` takes its ship's angles (and the turn of a spinning part) and sits at its
/// offset from it, turned with it.
void wide_world::part_follows(int index, int parent) {
    auto& o = bodies[static_cast<std::size_t>(index)];
    const auto& p = bodies[static_cast<std::size_t>(parent)];
    o.step = p.step;
    o.speed = p.speed;
    if (index != viewpoint) {
        angle yaw = 0, pitch = 0, roll = 0;
        const auto spin = static_cast<angle>(static_cast<std::uint32_t>(o.damage_dealt) << 16);
        if (o.flag_36 == 0)
            yaw = spin;
        else if (o.flag_36 == 1)
            pitch = spin;
        else if (o.flag_36 == 2)
            roll = spin;
        o.set_facing(turned(p.facing, yaw, pitch, roll));
    }
    // (A ship set down takes its parts with it: they are set down too.)
    if (o.ship_set_downs != p.set_downs) {
        o.ship_set_downs = p.set_downs;
        ++o.set_downs;
    }
    o.previous = o.at;
    const vec64 off = rotate(p.facing, {static_cast<i64>(o.part_offset[0]) * 256,
                                        static_cast<i64>(o.part_offset[1]) * 256,
                                        static_cast<i64>(o.part_offset[2]) * 256});
    o.at = held_in_world(plus(widen(p.at), off));
}

/// Every part follows the last ship before it in the table.
void wide_world::settle_parts() {
    int parent = 0;
    for (int i = 0; i < count; ++i) {
        auto& o = bodies[static_cast<std::size_t>(i)];
        if (o.state() == 0)
            continue;
        if (o.category == 7)
            part_follows(i, parent);
        else
            parent = i;
    }
}

// ---- the approach, the demand and the end ----------------------------------------------------

void wide_world::fade(int which, std::int16_t level) {
    if (level != 0x100)
        fade_level[static_cast<std::size_t>(which & 1)] = level;
}

void wide_world::approach_step() {
    if (!is_alien(env_.species) || !approach.target_chosen)
        return;
    if (phase == 0 && !over) {
        if (!approach.power)
            return;
        const auto refuses = approach_answer.refuses;
        if (approach.treaty) {
            emit(event::kind::message, static_cast<int>(fight_message::treaty));
        } else if (refuses == refusal::forbids) {
            emit(event::kind::message, static_cast<int>(fight_message::forbidden));
        } else if (refuses == refusal::forbids_second) {
            emit(event::kind::message, static_cast<int>(fight_message::forbidden_second));
        } else {
            emit(event::kind::message, static_cast<int>(fight_message::cease_approach));
            warning_clock =
                static_cast<std::int16_t>(env_.frame_ticks * env_.numbers.warning_ticks);
            phase = 1;
        }
    } else if (phase == 1) {
        if (!approach.power) {
            phase = 0;
            return;
        }
        if (--warning_clock == 0) {
            emit(event::kind::message, static_cast<int>(fight_message::hostilities));
            phase = 2;
        }
    }
}

bool wide_world::weapon_chosen(int weapon) {
    const auto rules = approach_answer;
    const bool at_them = approach.target_chosen || rules.shot_counts_unseen;
    if (is_alien(env_.species) && at_them && phase < 2 && weapon < 4 && !over) {
        // (A game may let the fighter craft go from a ship that is hailed, not at war.)
        const bool hailed = approach.treaty || rules.refuses != refusal::no;
        if (weapon == 2 && hailed && env_.numbers.fighter_launch_in_hail != 0)
            return true;
        if (approach.treaty) {
            emit(event::kind::message, static_cast<int>(fight_message::treaty));
            return false;
        }
        if (rules.refuses != refusal::no) {
            emit(event::kind::message, static_cast<int>(rules.refuses == refusal::forbids
                                                            ? fight_message::forbidden
                                                            : fight_message::forbidden_second));
            if (rules.halts_throttle)
                emit(event::kind::halted);
            return false;
        }
        emit(event::kind::message, static_cast<int>(fight_message::hostilities));
        phase = 2;
    }
    return true;
}

void wide_world::finish(fight_message text) {
    if (over)
        return;
    over = true;
    emit(event::kind::message, static_cast<int>(text));
    emit(event::kind::sound, 0x18);
    const int basis = (phase == 3 ? retreat_score : score) / env_.numbers.salvage_divisor;
    int pieces = basis > 0 ? env_.rng->below(static_cast<std::int16_t>(basis)) : 0;
    if (basis == 0)
        (void)env_.rng->next15();
    pieces += absorbed >> env_.numbers.salvage_absorbed_shift;
    pieces = std::min(pieces, basis);
    for (int i = 0; i < pieces; ++i) {
        // (Where several species fought, each piece is from one of the wrecks in turn.)
        const auto* table = &salvage;
        if (!wrecks.empty()) {
            const int of = wrecks[static_cast<std::size_t>(i) % wrecks.size()];
            const auto at = std::find(env_.allies.begin(), env_.allies.end(), of);
            const auto k = static_cast<std::size_t>(at - env_.allies.begin());
            if (at != env_.allies.end() && k < ally_salvage.size())
                table = &ally_salvage[k];
        }
        emit(event::kind::loot, (*table)[env_.rng->next15() & 7]);
    }
    phase = 0;
}

void wide_world::flee(int index, std::int32_t gap) {
    if (env_.numbers.flee_distance < gap)
        remove(index);
    // (Where several species fight, each runs on its own: the whole fight is in its retreat only
    // once no species that has not run has ships left.)
    if (!env_.allies.empty()) {
        const auto owner =
            static_cast<std::uint8_t>(bodies[static_cast<std::size_t>(index)].owner & 0x7F);
        if (std::find(ran.begin(), ran.end(), owner) == ran.end())
            ran.push_back(owner);
        for (int i = 2; i < count; ++i) {
            const auto& o = bodies[static_cast<std::size_t>(i)];
            if (o.state() != 0 && o.category >= 3 && o.category <= 6 && !(o.owner & 0x80) &&
                is_enemy(o.owner) && std::find(ran.begin(), ran.end(), o.owner) == ran.end())
                return;
        }
    }
    if (phase != 3) {
        phase = 3;
        retreat_score = score;
    }
}

int wide_world::surrender() {
    if (demand_count == -1) {
        emit(event::kind::message, static_cast<int>(fight_message::jettison_refused));
        return -1;
    }
    if (over)
        return -1;
    over = true;
    phase = 4;
    for (int pass = 0; pass < 2; ++pass)
        for (int j = 0; j < count; ++j) {
            const auto& other = bodies[static_cast<std::size_t>(j)];
            if (!(other.owner & 0x80) && (other.owner & 0x7F) != 1)
                remove(j);
        }
    emit(event::kind::surrendered, demand_count);
    return demand_count;
}

void wide_world::begin_demand() {
    demand_count = static_cast<std::int16_t>(
        (env_.rng->next15() & env_.numbers.demand_spread_mask) + env_.numbers.demand_least);
    demand_clock = static_cast<std::int16_t>(env_.frame_ticks * env_.numbers.demand_first_ticks);
}

void wide_world::tick_demand() {
    if (level <= 1)
        return;
    demand_clock = static_cast<std::int16_t>(demand_clock - 1);
    if (demand_clock == 0) {
        ++demand_count;
        emit(event::kind::demand, demand_count);
        demand_clock = static_cast<std::int16_t>(env_.frame_ticks * env_.numbers.demand_next_ticks);
    }
}

void wide_world::advance_beat() {
    beat_clock += env_.move_ticks;
    if (beat_clock > env_.numbers.beat_length) {
        beat_clock -= env_.numbers.beat_length;
        beat = beat_count++;
    } else {
        beat = 0xFFFF;
    }
}

void wide_world::end_frame() {
    for (std::size_t i = 0; i < spin_angles.size(); ++i)
        spin_angles[i] = static_cast<std::int16_t>(
            spin_angles[i] + env_.move_ticks * env_.numbers.spin_rate * static_cast<int>(i + 1));
    held = std::any_of(beams.begin(), beams.end(),
                       [this](const auto& beam) { return beam.second == viewpoint; });
    fired_now = false;
    if (alarm_frames != 0)
        --alarm_frames;
}

void wide_world::clear_lights() {
    beams.clear();
    ray.reset();
}

bool wide_world::give_up(int craft) {
    if (held)
        return false;
    remove(craft);
    return true;
}

int wide_world::matching_speed(int craft, int target) const {
    return std::min(bodies[static_cast<std::size_t>(target)].speed,
                    bodies[static_cast<std::size_t>(craft)].top_speed);
}

void wide_world::shot_heard(int target) {
    if (target == (viewpoint == 1 ? 0 : viewpoint))
        emit(event::kind::sound, 4);
}

/// A craft that has strayed too far from the ship turns back toward it.
void wide_world::come_home(int index) {
    auto& self = bodies[static_cast<std::size_t>(index)];
    const int too_far = env_.numbers.come_home_distance;
    const auto d = offset(0, index);
    if (std::abs(d[0]) < too_far && std::abs(d[1]) < too_far && std::abs(d[2]) < too_far) {
        self.leash_told = 0;
        return;
    }
    if (numbers_.leash_banner != 0 && index == viewpoint && self.leash_told == 0) {
        self.leash_told = 1;
        emit(event::kind::leash, index);
    }
    const auto a = aim_at(index, 0);
    self.want_yaw = a.yaw_error;
    self.want_pitch = a.pitch_error;
}

/// The nearest of the player's other craft that is closer than `gap`, else the player.
void wide_world::retarget_nearest(int index, std::int32_t gap) {
    auto& self = bodies[static_cast<std::size_t>(index)];
    self.target = 0;
    i32 best = gap;
    for (int i = 2; i < count; ++i) {
        const auto& o = bodies[static_cast<std::size_t>(i)];
        if (o.category <= 1 || o.category == 7 || o.owner != 1)
            continue;
        const i32 g = aim_at(index, i).gap;
        if (g < best) {
            self.target = i;
            best = g;
        }
    }
}

void wide_world::record_strike(combat::strike::weapon how, combat::strike::result what, int victim,
                               int shooter, const vec& at, int damage, int box) {
    if (numbers_.hit_effects == 0 || strikes.size() >= 64)
        return;
    const auto& v = bodies[static_cast<std::size_t>(victim)];
    combat::strike s;
    s.how = how, s.what = what, s.victim = victim, s.shooter = shooter, s.damage = damage;
    s.box = box;
    const vec64 d = minus(at, v.at);
    s.offset = {narrow(d.x), narrow(d.y), narrow(d.z)};
    const auto local = unrotate(v.facing, d);
    s.direction = {narrow(local.x), narrow(local.y), narrow(local.z)};
    s.ours = victim == 0 || (victim >= 2 && v.owner == 1);
    strikes.push_back(s);
}

vec wide_world::along_path(const vec& from, const vec& to, std::uint32_t t) {
    const auto along = [&](i32 a, i32 b) {
        return narrow(i64{a} + (i64{b} - a) * static_cast<i64>(t) / 65536);
    };
    return {along(from.x, to.x), along(from.y, to.y), along(from.z, to.z)};
}

void wide_world::hit_player(std::int32_t damage, std::int32_t from) {
    const auto struck = events.size();
    emit(event::kind::player_struck, damage);
    const auto draw = env_.rng->next15();
    const auto roll = static_cast<std::uint8_t>(draw);
    const int size = static_cast<std::int16_t>(from < 0 ? -from : from);
    const int shield = size < 0x4000 ? shield_front : shield_back;
    auto& p = bodies[0];
    // The shield turns aside `shield` in eight. What is turned aside over and above that is a
    // percent of all hits, taken out of those the eighths let by with the draw's high bits, which
    // the eighths do not read: a fight with none goes as it did.
    const int extra = size < 0x4000 ? shield_front_extra : shield_back_extra;
    const int high = (draw >> 8) & 127;
    const bool shielded = shield > (roll & 7) ||
                          (extra > 0 && shield < 8 && high * 100 * (8 - shield) < extra * 128 * 8);
    // What struck, where it is told; else a beam, at the nose or the stern by the side it came
    // from.
    blow_cause cause = std::exchange(cause_, blow_cause{});
    static_assert(
        static_cast<int>(event::blow::ray) == static_cast<int>(combat::strike::weapon::ray) &&
        static_cast<int>(event::blow::beam) == static_cast<int>(combat::strike::weapon::beam));
    events[struck].other = event::struck(static_cast<event::blow>(cause.how), shielded);
    // (Where several species fight, the blow says whose it was: the hit acts as theirs do.)
    int by = 0;
    if (!env_.allies.empty() && cause.set && cause.shooter >= 0 && cause.shooter < capacity())
        by = bodies[static_cast<std::size_t>(cause.shooter)].owner & 0x7F;
    events[struck].species = by;
    if (numbers_.hit_effects != 0) {
        if (!cause.set) {
            const i64 reach = static_cast<i64>(p.radius) * 256 * (size < 0x4000 ? 1 : -1);
            cause.at = held_in_world(
                plus(widen(p.at), vec64{mul30(reach, p.facing[1]), mul30(reach, p.facing[4]),
                                        mul30(reach, p.facing[7])}));
            // (It goes against the nose when it came from in front.)
            const i32 way = size < 0x4000 ? -(1 << 30) : (1 << 30);
            cause.heading = {static_cast<i32>(mul30(way, p.facing[1])),
                             static_cast<i32>(mul30(way, p.facing[4])),
                             static_cast<i32>(mul30(way, p.facing[7]))};
        }
        record_strike(cause.how,
                      shielded ? combat::strike::result::shield : combat::strike::result::hull, 0,
                      cause.shooter, cause.at, shielded ? 0 : damage, cause.box);
    }
    if (shielded)
        return; // the shields took it
    // A blow that carries no momentum of its own still moves the ship a little, as the pack says
    // (a ram has its bump's impulse already).
    if (numbers_.hit_nudge > 0 && numbers_.hit_effects != 0 && !cause.carries_momentum &&
        cause.how != combat::strike::weapon::ram && damage > 0) {
        nudge_player(damage, cause.at, cause.heading);
    }
    p.damage_taken += damage;
    if (p.damage_taken >= damage_unit) {
        emit(event::kind::player_hit, p.damage_taken / damage_unit);
        events.back().species = by;
        p.damage_taken = p.damage_taken % damage_unit;
    }
}

// ---- weapons ---------------------------------------------------------------------------------

namespace {
/// A body's own offset (units) turned into the world's and added to its place.
vec placed(const body& p, i64 x, i64 y, i64 z) {
    const vec64 off = rotate(p.facing, {x * 256, y * 256, z * 256});
    return held_in_world(plus(widen(p.at), off));
}
} // namespace

int wide_world::launch_missile(int type, int target) {
    if (type < 0 || !env_.weapons || type >= env_.weapons->count)
        return -1;
    const auto t = static_cast<std::size_t>(type);
    const auto& ws = *env_.weapons;
    const int n = allocate();
    if (n < 0)
        return -1;
    if (ws.guidance[t] == 0 &&
        unguided.size() >= static_cast<std::size_t>(env_.numbers.unguided_limit))
        return -1;
    auto& m = bodies[static_cast<std::size_t>(n)];
    const auto& p = bodies[0];
    m.want_yaw = m.want_pitch = 0;
    m.set_facing(p.facing);
    const int down =
        type == 1
            ? -env_.numbers.homing_drop
            : -(env_.move_ticks * env_.numbers.launch_drop_per_tick + env_.numbers.launch_drop);
    const auto& at = ws.launch_at[t];
    m.at = m.previous = at ? placed(p, (*at)[0], (*at)[1], (*at)[2]) : placed(p, 0, 0, down);
    m.speed = m.top_speed = ws.speed[t];
    m.weapons = ws.parts[t];
    m.damage_dealt = ws.damage[t];
    m.kind = ws.guidance[t];
    m.launch_type = static_cast<std::int8_t>(type);
    m.grace = env_.numbers.launch_grace_frames;
    m.radius = m.hull = env_.numbers.missile_radius;
    if (m.damage_dealt == 0) {
        m.set_state(0x103);
        m.model = 0;
    } else {
        m.set_state(0x102);
        m.model = 2;
        m.hull = env_.numbers.armed_missile_hull;
    }
    // (A kind that names its model is that, drawn and tested as it; the state stays the craft's.)
    if (ws.model[t] >= 0)
        m.model = static_cast<std::uint16_t>(ws.model[t]);
    // (With `missile_mass` the launched body weighs that: one mass for the recoil that launched it,
    // for what it does on a bump and for what a blast does to it, so that momentum is kept through
    // all three. A kind may give its own.)
    const int weighs = ws.missile_mass[t] > 0 ? ws.missile_mass[t] : numbers_.missile_mass;
    if (weighs > 0)
        m.mass = static_cast<i32>(std::clamp<i64>((i64{weighs} + 500) / 1000, 1, 65535));
    if (numbers_.shots_inherit_velocity != 0)
        m.drift = velocity_of(p);
    if (ws.eject_frames[t] > 0) {
        // Pushed out of the bay: the drive is off for the frames of the push, and the craft goes
        // down in the ship's own frame as well as on with the ship's way.
        const i64 push = static_cast<i64>(ws.eject_speed[t]) * to_fine_speed(1);
        const vec64 down = rotate(p.facing, {0, 0, -push});
        m.drift = {narrow(static_cast<i64>(m.drift.x) + down.x),
                   narrow(static_cast<i64>(m.drift.y) + down.y),
                   narrow(static_cast<i64>(m.drift.z) + down.z)};
        m.speed = 0;
        m.eject = ws.eject_frames[t];
        if (ws.eject_release_frames[t] > 0) {
            m.release_left = ws.eject_release_frames[t];
            m.release_push = {narrow(down.x), narrow(down.y), narrow(down.z)};
        }
    }
    m.target = target;
    m.turn_rate = ws.turn_rate[t] > 0 ? ws.turn_rate[t] : env_.numbers.missile_turn_rate;
    if (ws.top_speed[t] > 0) {
        // (It leaves at `speed`, which is what the ship's recoil is of, and its drive does the
        // rest.)
        m.top_speed = m.want_speed = ws.top_speed[t];
        m.accel = ws.accel[t];
    }
    m.timer = -1;
    if (m.kind == 0)
        unguided.push_back(n);
    if (launched.size() < static_cast<std::size_t>(env_.numbers.launched_limit))
        launched.push_back(n);
    recoil_from(0, n);
    emit(event::kind::sound, 5);
    return n;
}

int wide_world::launch_pod() {
    const int n = allocate();
    if (n < 0)
        return -1;
    auto& m = bodies[static_cast<std::size_t>(n)];
    const auto& p = bodies[0];
    m.want_yaw = m.want_pitch = 0;
    m.set_facing(p.facing);
    m.at = m.previous = placed(
        p, 0, 0, -(env_.move_ticks * env_.numbers.launch_drop_per_tick + env_.numbers.launch_drop));
    m.speed = m.top_speed = env_.numbers.pod_speed;
    m.radius = m.hull = env_.numbers.pod_radius;
    m.model = 0;
    m.set_state(0x104);
    m.timer = env_.frame_ticks * env_.numbers.pod_ticks;
    emit(event::kind::sound, 5);
    return n;
}

int wide_world::launch_probe() {
    const int n = allocate();
    if (n < 0)
        return -1;
    if (env_.options.one_probe_at_a_time && probe_out)
        return -1;
    probe_out = env_.options.one_probe_at_a_time;
    auto& m = bodies[static_cast<std::size_t>(n)];
    const auto& p = bodies[0];
    m.want_yaw = m.want_pitch = 0;
    m.set_facing(p.facing);
    // (Where the eye is far from the ship's centre the buoy leaves from ahead of the eye, to be
    // seen going; from under the centre it would start behind the camera.)
    m.at = m.previous =
        env_.numbers.probe_ahead > 0
            ? placed(p, eye_offset[0], static_cast<i64>(eye_offset[1]) + env_.numbers.probe_ahead,
                     static_cast<i64>(eye_offset[2]) - env_.numbers.probe_drop)
            : placed(p, 0, 0, -env_.numbers.probe_drop);
    m.speed = m.top_speed = env_.numbers.probe_speed;
    m.radius = m.hull = env_.numbers.probe_radius;
    m.model = 13;
    m.set_state(0x104);
    m.timer = env_.frame_ticks * env_.numbers.probe_ticks;
    emit(event::kind::sound, 5);
    return n;
}

// ---- the recall -------------------------------------------------------------------------------

std::array<std::int32_t, 3> wide_world::bay_offset(int type) const {
    if (env_.weapons && type >= 0 && type < env_.weapons->count)
        if (const auto& at = env_.weapons->launch_at[static_cast<std::size_t>(type)]; at)
            return *at;
    return {0, 0,
            type == 1 ? -env_.numbers.homing_drop
                      : -(env_.move_ticks * env_.numbers.launch_drop_per_tick +
                          env_.numbers.launch_drop)};
}

int wide_world::recall(int craft) {
    if (numbers_.recall_frames <= 0 || held || craft < 2 || craft >= count)
        return 0;
    auto& o = bodies[static_cast<std::size_t>(craft)];
    if (o.state() == 0 || (o.owner & 0x80) || o.owner != 1 || o.launch_type < 0 ||
        (o.category != 2 && o.category != 3))
        return 0;
    asked_[static_cast<std::size_t>(craft)] = {};
    if (o.recall != 0) {
        o.recall = 0;
        o.recall_stage = 0;
        return 2;
    }
    // (A craft still being pushed out of its bay is not pushed any more: the recall flies it.)
    o.recall = numbers_.recall_frames;
    o.recall_stage = 0;
    o.eject = 0;
    o.release_left = 0;
    o.release_push = {};
    o.leash_told = 0;
    return 1;
}

namespace {

i64 dot(const vec64& a, const vec64& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

/// Where a craft at `from` is to steer to reach `goal` without crossing the ship's hull: `goal`
/// itself when the line between them clears a sphere of `radius` fine units about the ship, else a
/// point on a sphere a fifth wider, in the direction of the line's nearest point to the ship's
/// middle (so the craft slides round the hull). Worked out in sixteenths of a unit so that the
/// products stay within 64 bits.
vec round_the_hull(const vec& from, const vec& goal, const body& ship, i64 radius) {
    constexpr int shift = 12;
    const auto shrunk = [](vec64 v) { return vec64{v.x >> shift, v.y >> shift, v.z >> shift}; };
    const vec64 c = shrunk(minus(from, ship.at));
    const vec64 g = shrunk(minus(goal, ship.at));
    const i64 r = radius >> shift;
    if (dot(c, c) <= r * r || dot(g, g) <= r * r)
        return goal;
    const vec64 d{g.x - c.x, g.y - c.y, g.z - c.z};
    const i64 den = dot(d, d);
    if (den == 0)
        return goal;
    const i64 num = -dot(c, d);
    vec64 p = c;
    if (num >= den)
        p = g;
    else if (num > 0)
        p = {c.x + d.x * num / den, c.y + d.y * num / den, c.z + d.z * num / den};
    if (dot(p, p) >= r * r)
        return goal;
    vec u = unit30(p);
    if (u.x == 0 && u.y == 0 && u.z == 0)
        u = {ship.facing[0], ship.facing[3],
             ship.facing[6]}; // (dead ahead of the middle: to the right)
    const i64 reach = radius + radius / 5;
    return held_in_world(
        plus(widen(ship.at), {mul30(reach, u.x), mul30(reach, u.y), mul30(reach, u.z)}));
}

/// The angle `now` moved toward `goal` by no more than `step`, the short way round.
angle turned_toward(angle now, angle goal, i64 step) {
    const i64 diff = static_cast<std::int32_t>(goal - now);
    if (abs64(diff) <= step)
        return goal;
    return now + static_cast<angle>(static_cast<std::uint32_t>(diff > 0 ? step : -step));
}
} // namespace

bool wide_world::recall_step(int index) {
    auto& o = bodies[static_cast<std::size_t>(index)];
    const auto& tug = bodies[0];
    if (--o.recall <= 0) {
        o.recall = 0;
        o.recall_stage = 0;
        emit(event::kind::recall_timeout, index);
        return false;
    }
    const auto off = bay_offset(o.launch_type);
    const i64 tolerance = numbers_.recall_tolerance;
    const i64 standoff = numbers_.recall_standoff;
    const vec bay = placed(tug, off[0], off[1], off[2]);
    const vec64 from_bay = minus(o.at, bay);
    const i64 to_bay = length(from_bay) >> fine_shift;
    if (o.recall_stage == 0) {
        // The funnel under the bay: below it, no farther across than it is deep, near enough.
        const vec64 local = unrotate(tug.facing, from_bay);
        const i64 below = -(local.z >> fine_shift);
        const i64 across = length({local.x, local.y, 0}) >> fine_shift;
        if (standoff == 0 ||
            (below > 0 && across <= std::max(below, 2 * tolerance) && to_bay <= 2 * standoff))
            o.recall_stage = 1;
    }
    // (The craft goes with the ship: its steering and speed are the approach against the ship's
    // own velocity. Whatever it was pushed or bumped into is not kept.)
    const vec ship_velocity = velocity_of(tug);
    // (The bay's own velocity is the ship's with the turn of the ship's attitude in it: a bay
    // far from the middle swings with every turn of the ship, and a craft that only went with the
    // ship's middle could not keep up with it.)
    vec bay_velocity = ship_velocity;
    if (!plans_.empty() && plans_[0].moves) {
        const vec64 then = rotate(plans_[0].start, {std::int64_t{off[0]} << fine_shift,
                                                    std::int64_t{off[1]} << fine_shift,
                                                    std::int64_t{off[2]} << fine_shift});
        const vec64 moved = minus(bay, held_in_world(plus(widen(tug.previous), then)));
        bay_velocity = {narrow(moved.x), narrow(moved.y), narrow(moved.z)};
    }
    o.spin = {};
    o.spin_frac = {};
    o.drift_frac = {};
    o.fall = {};
    o.want_speed = 0;
    o.accel = 0;
    const i64 top = o.top_speed > 0 ? o.top_speed : 255;
    const i64 fast = std::min<i64>(numbers_.recall_speed, top);
    const i64 close = std::min<i64>(numbers_.recall_close_speed, fast);
    if (o.recall_stage == 0) {
        const vec stage = placed(tug, off[0], off[1], static_cast<i64>(off[2]) - standoff);
        const i64 to_stage = length(minus(stage, o.at)) >> fine_shift;
        body goal;
        goal.at = round_the_hull(o.at, stage, tug,
                                 (static_cast<i64>(std::max(tug.radius, 1)) * 5 / 4) << fine_shift);
        const auto a = aim_between(o.at, o.facing, 0, goal);
        o.want_yaw = a.yaw_error;
        o.want_pitch = a.pitch_error;
        // (Not far off its line it goes at its pace; turning round it slows to the closing speed.)
        i64 v = std::min(fast, 2 * close + to_stage / 4);
        if (abs64(a.yaw_error) + abs64(a.pitch_error) > 0x2000)
            v = std::min(v, close);
        o.speed = static_cast<std::int32_t>(v);
        o.drift = ship_velocity;
        return false;
    }
    // The funnel: the craft lines up with the ship, the velocity of the ship is its own and it
    // rises into the bay at a speed that falls with the distance.
    const i64 step =
        std::max<i64>(abs64(o.turn_rate), 2048) * to_angle / std::max(1, env_.frame_ticks);
    const angle heading = turned_toward(o.heading, tug.heading, step);
    const angle pitch = turned_toward(o.pitch, tug.pitch, step);
    const angle roll = turned_toward(o.roll, tug.roll, step);
    constexpr i64 lined = i64{1} << 28; // (a sixteenth of a turn)
    const bool lined_up = abs64(static_cast<std::int32_t>(tug.heading - o.heading)) < lined &&
                          abs64(static_cast<std::int32_t>(tug.pitch - o.pitch)) < lined &&
                          abs64(static_cast<std::int32_t>(tug.roll - o.roll)) < lined;
    o.set_angles(heading, pitch, roll);
    o.want_yaw = o.want_pitch = 0;
    o.speed = 0;
    if (to_bay <= tolerance && lined_up) {
        emit(event::kind::craft_docked, o.launch_type, index);
        remove(index);
        return true;
    }
    const i64 v = to_bay <= tolerance ? 0 : std::min(fast, close + to_bay / 4);
    const vec unit = unit30(minus(bay, o.at));
    const i64 push = v * to_fine_speed(1);
    o.drift = {narrow(static_cast<i64>(bay_velocity.x) + mul30(push, unit.x)),
               narrow(static_cast<i64>(bay_velocity.y) + mul30(push, unit.y)),
               narrow(static_cast<i64>(bay_velocity.z) + mul30(push, unit.z))};
    return false;
}

// ---- a fighter left by its pilot --------------------------------------------------------------

bool wide_world::keeps_station(int index) const {
    if (numbers_.craft_station <= 0 || !fighter_mind_ || index < 2 || index >= count ||
        index == viewpoint || index == wingman_.craft)
        return false;
    const auto& o = bodies[static_cast<std::size_t>(index)];
    return o.state() != 0 && o.owner == 1 && o.category == 3 && o.launch_type >= 0 &&
           o.flown != 0 && o.recall == 0 && o.eject == 0;
}

void wide_world::station_step(int index) {
    auto& o = bodies[static_cast<std::size_t>(index)];
    const auto& tug = bodies[0];
    // Its place by how many fighters were launched before it and are still out: to the right, to
    // the left, and two above.
    int slot = 0;
    for (const int other : unguided) {
        if (other == index)
            break;
        slot += bodies[static_cast<std::size_t>(other)].category == 3;
    }
    const i64 far = numbers_.craft_station;
    const std::array<std::array<i64, 2>, 4> places{
        {{far, far / 4}, {-far, far / 4}, {far / 3, far}, {-far / 3, far}}};
    const i64 across = places[static_cast<std::size_t>(slot % 4)][0];
    const i64 up = places[static_cast<std::size_t>(slot % 4)][1];
    const vec goal = placed(tug, across, 0, up);
    const i64 away = length(minus(goal, o.at)) >> fine_shift;
    const i64 tolerance = numbers_.recall_tolerance;
    // (The place's own velocity, with the swing of the ship's turns in it, as a bay's is.)
    vec goal_velocity = velocity_of(tug);
    if (!plans_.empty() && plans_[0].moves) {
        const vec64 then = rotate(plans_[0].start, {across << fine_shift, 0, up << fine_shift});
        const vec64 moved = minus(goal, held_in_world(plus(widen(tug.previous), then)));
        goal_velocity = {narrow(moved.x), narrow(moved.y), narrow(moved.z)};
    }
    o.spin = {};
    o.spin_frac = {};
    o.drift_frac = {};
    o.fall = {};
    o.want_speed = 0;
    o.accel = 0;
    const i64 top = o.top_speed > 0 ? o.top_speed : 255;
    const i64 fast = std::min<i64>(numbers_.recall_speed, top);
    const i64 close = std::min<i64>(numbers_.recall_close_speed, fast);
    if (away > std::max<i64>(8 * tolerance, 300)) {
        // Far from it: nose first, round the ship's hull.
        body to;
        to.at = round_the_hull(o.at, goal, tug,
                               (static_cast<i64>(std::max(tug.radius, 1)) * 3 / 2) << fine_shift);
        const auto a = aim_between(o.at, o.facing, 0, to);
        o.want_yaw = a.yaw_error;
        o.want_pitch = a.pitch_error;
        i64 v = std::min(fast, 2 * close + away / 4);
        if (abs64(a.yaw_error) + abs64(a.pitch_error) > 0x2000)
            v = std::min(v, close);
        o.speed = static_cast<std::int32_t>(v);
        o.drift = velocity_of(tug);
        return;
    }
    // There: it keeps the heading, pitch and roll it has (whatever it ended its flight with, or
    // had when its pilot left it) and goes with its place.
    o.want_yaw = o.want_pitch = 0;
    o.speed = 0;
    const i64 v = away <= tolerance ? 0 : std::min(fast, close + away / 4);
    const vec unit = unit30(minus(goal, o.at));
    const i64 push = v * to_fine_speed(1);
    o.drift = {narrow(static_cast<i64>(goal_velocity.x) + mul30(push, unit.x)),
               narrow(static_cast<i64>(goal_velocity.y) + mul30(push, unit.y)),
               narrow(static_cast<i64>(goal_velocity.z) + mul30(push, unit.z))};
}

// ---- the turret working by itself --------------------------------------------------------------

namespace {
/// The two angles (about up, then about the right) that turn a nose along `d`, as `fire_bolt`
/// takes them.
std::pair<angle, angle> angles_along(const vec64& d) {
    const auto level = static_cast<i64>(isqrt64(static_cast<std::uint64_t>(d.x * d.x + d.y * d.y)));
    return {atan2_turn(d.y, d.x), atan2_turn(level, d.z)};
}
} // namespace

bool wide_world::fleet_ship_to_shoot(int index) const {
    if (index < 2 || index >= count)
        return false;
    const auto& o = bodies[static_cast<std::size_t>(index)];
    // (A ship that keeps its weapons' shield turns a cannon's bolt away: it is not shot at.)
    return o.state() != 0 && !(o.owner & 0x80) && is_enemy(o.owner) && o.category >= 3 &&
           o.category <= 6 && o.weapons == 0;
}

bool wide_world::gunner_may_take(int index) const {
    return fleet_ship_to_shoot(index) &&
           distance(0, index) - bodies[static_cast<std::size_t>(index)].radius <=
               numbers_.gunner_reach;
}

std::int32_t wide_world::gunner_draw() {
    gunner_.draws = gunner_.draws * 1103515245u + 12345u;
    const std::int32_t most = numbers_.gunner_error;
    return static_cast<std::int32_t>((gunner_.draws >> 16) %
                                     static_cast<std::uint32_t>(2 * most + 1)) -
           most;
}

void wide_world::gunner_rest() {
    gunner_.target = -1;
    gunner_.laid = false;
}

int wide_world::gunner_aim(int chosen) {
    if (numbers_.gunner_reach <= 0)
        return -1;
    auto& g = gunner_;
    const auto& ship = bodies[0];
    int want = gunner_may_take(chosen) ? chosen : -1;
    if (want < 0) {
        std::int32_t best = 0;
        for (int i = 2; i < count; ++i) {
            if (!gunner_may_take(i) || bodies[static_cast<std::size_t>(i)].top_speed <= 0)
                continue;
            // (The one it has is kept until another is a good deal nearer.)
            std::int32_t far = distance(0, i);
            if (i == g.target)
                far -= far / 5;
            if (want < 0 || far < best)
                want = i, best = far;
        }
    }
    if (!g.laid) {
        const auto [yaw, pitch] = angles_along({ship.facing[1], ship.facing[4], ship.facing[7]});
        g.yaw = yaw, g.pitch = pitch, g.laid = true;
    }
    if (want < 0) {
        g.target = -1;
        return -1;
    }
    if (want != g.target) {
        g.target = want;
        g.settle_left = numbers_.gunner_settle_frames;
        g.error_left = 0;
    }
    if (g.error_left <= 0) {
        g.off_yaw = gunner_draw();
        g.off_pitch = gunner_draw();
        g.error_left = numbers_.gunner_error_frames;
    }
    --g.error_left;
    // Where the target will be when a bolt reaches it (a bolt carries the ship's own velocity).
    const auto& o = bodies[static_cast<std::size_t>(want)];
    const vec64 d = minus(o.at, ship.at);
    const vec theirs = velocity_of(o), ours = velocity_of(ship);
    const i64 bolt = to_fine_speed(env_.numbers.bolt_speed);
    const i64 frames256 = bolt > 0 ? std::min<i64>(length(d) * 256 / bolt, 256 * 256) : 0;
    const bool carried = numbers_.shots_inherit_velocity != 0;
    const auto led = [&](i64 their, i64 our) {
        return (their - (carried ? our : 0)) * frames256 / 256 * numbers_.gunner_lead / 100;
    };
    const vec64 ahead{d.x + led(theirs.x, ours.x), d.y + led(theirs.y, ours.y),
                      d.z + led(theirs.z, ours.z)};
    auto [yaw, pitch] = angles_along(ahead);
    yaw += static_cast<angle>(static_cast<std::uint32_t>(g.off_yaw) << 16);
    pitch += static_cast<angle>(static_cast<std::uint32_t>(g.off_pitch) << 16);
    const i64 step = static_cast<i64>(numbers_.gunner_turn) * to_angle;
    g.yaw = turned_toward(g.yaw, yaw, step);
    g.pitch = turned_toward(g.pitch, pitch, step);
    if (g.settle_left > 0) {
        --g.settle_left;
        return -1;
    }
    const i64 within = static_cast<i64>(numbers_.gunner_fire_within) * to_angle;
    return abs64(static_cast<std::int32_t>(yaw - g.yaw)) <= within &&
                   abs64(static_cast<std::int32_t>(pitch - g.pitch)) <= within
               ? want
               : -1;
}

void wide_world::gunner_fire(int side, int range, bool heavy) {
    // The turret's body is turned along the aim for the shot and put back: how it lies is the
    // player's view of it.
    auto& turret = bodies[1];
    const auto heading = turret.heading, pitch = turret.pitch, roll = turret.roll;
    const auto facing = turret.facing;
    constexpr i32 one = 1 << 30;
    const mat level{one, 0, 0, 0, one, 0, 0, 0, one};
    turret.set_facing(turned(turned(level, gunner_.yaw, 0, 0), 0, gunner_.pitch, 0));
    fire_cannon(1, side, range, heavy);
    turret.heading = heading, turret.pitch = pitch, turret.roll = roll;
    turret.facing = facing;
}

// ---- a fighter flying by itself ----------------------------------------------------------------

namespace {
/// How fast the speed of a craft that flies by itself changes (speed units a frame), how many
/// frames of closing it looks ahead for a ship in its way, and for how many frames at most it
/// breaks off.
constexpr std::int32_t wingman_speed_step = 8;
constexpr i64 wingman_look_frames = 16;
constexpr int wingman_break_frames = 120;
} // namespace

bool wide_world::wingman_may_fly(int index) const {
    if (index < 2 || index >= count || index == viewpoint)
        return false;
    const auto& o = bodies[static_cast<std::size_t>(index)];
    return o.state() != 0 && o.owner == 1 && o.category == 3 && o.launch_type >= 0 &&
           o.weapons != 0 && o.recall == 0 && o.eject == 0;
}

std::int32_t wide_world::wingman_draw() {
    wingman_.draws = wingman_.draws * 1103515245u + 12345u;
    const std::int32_t most = numbers_.wingman_error;
    return static_cast<std::int32_t>((wingman_.draws >> 16) %
                                     static_cast<std::uint32_t>(2 * most + 1)) -
           most;
}

void wide_world::wingman_rest() {
    auto& w = wingman_;
    if (w.craft >= 0 && w.craft < count) {
        // (What it had asked of the craft is not turned by after it.)
        auto& o = bodies[static_cast<std::size_t>(w.craft)];
        o.want_yaw = o.want_pitch = 0;
    }
    w.craft = w.target = w.break_from = -1;
    w.break_left = 0;
    w.away = {};
}

int wide_world::wingman_in_the_way(int craft) const {
    const auto& me = bodies[static_cast<std::size_t>(craft)];
    const vec ours = velocity_of(me);
    int found = -1;
    i64 nearest = 0;
    for (int i = 0; i < count; ++i) {
        const auto& o = bodies[static_cast<std::size_t>(i)];
        // (The ship it left and every ship that is not the player's: what it can run into.)
        if (i != 0 && (o.state() == 0 || (o.owner & 0x80) || o.owner == 1 ||
                       !(o.category == 3 || o.category == 5 || o.category == 6)))
            continue;
        const vec64 d = minus(o.at, me.at);
        const vec toward = unit30(d);
        // (Only what is ahead of its nose: what it is leaving behind is no matter.)
        if (mul30(toward.x, me.facing[1]) + mul30(toward.y, me.facing[4]) +
                mul30(toward.z, me.facing[7]) <=
            0)
            continue;
        const vec theirs = velocity_of(o);
        const i64 closing = mul30(static_cast<i64>(ours.x) - theirs.x, toward.x) +
                            mul30(static_cast<i64>(ours.y) - theirs.y, toward.y) +
                            mul30(static_cast<i64>(ours.z) - theirs.z, toward.z);
        const i64 gap = (length(d) >> fine_shift) - o.radius - me.radius;
        // (Its own ship is passed closer: it is often by it.)
        const i64 clear = i == 0 ? numbers_.wingman_clear / 4 : numbers_.wingman_clear;
        if (gap >= clear + (std::max<i64>(closing, 0) * wingman_look_frames >> fine_shift))
            continue;
        if (found < 0 || gap < nearest)
            found = i, nearest = gap;
    }
    return found;
}

int wide_world::wingman_fly(int chosen) {
    if (numbers_.wingman_range <= 0)
        return -1;
    auto& w = wingman_;
    int craft = wingman_may_fly(w.craft) ? w.craft : -1;
    if (craft < 0)
        for (const int i : unguided)
            if (wingman_may_fly(i)) {
                craft = i;
                break;
            }
    const auto from_ship = [this](int i) {
        return distance(0, i) - bodies[static_cast<std::size_t>(i)].radius;
    };
    int want =
        fleet_ship_to_shoot(chosen) && from_ship(chosen) <= numbers_.wingman_range ? chosen : -1;
    if (want < 0) {
        std::int32_t best = 0;
        for (int i = 2; i < count; ++i) {
            if (!fleet_ship_to_shoot(i) || bodies[static_cast<std::size_t>(i)].top_speed <= 0 ||
                from_ship(i) > numbers_.wingman_guard)
                continue;
            // (The one it has is kept until another is a good deal nearer.)
            std::int32_t far = distance(0, i);
            if (i == w.target)
                far -= far / 5;
            if (want < 0 || far < best)
                want = i, best = far;
        }
    }
    if (craft < 0 || want < 0) {
        wingman_rest();
        return -1;
    }
    if (craft != w.craft) {
        wingman_rest();
        w.craft = craft;
    }
    if (want != w.target) {
        w.target = want;
        w.settle_left = numbers_.wingman_settle_frames;
        w.error_left = 0;
    }
    if (w.error_left <= 0) {
        w.off_yaw = wingman_draw();
        w.off_pitch = wingman_draw();
        w.error_left = numbers_.wingman_error_frames;
    }
    --w.error_left;
    const bool settling = w.settle_left > 0;
    if (settling)
        --w.settle_left;

    auto& me = bodies[static_cast<std::size_t>(craft)];
    me.flown = 1; // (let go, it comes back to its station)
    me.accel = me.want_speed = 0;
    const auto& o = bodies[static_cast<std::size_t>(want)];
    const i64 gap = (length(minus(o.at, me.at)) >> fine_shift) - o.radius - me.radius;

    // About to run into something? Then it breaks off to a side, and a little back, and keeps that
    // way until it has room to come round again. The side is the one its nose is already on, but
    // for a ship that is going across its way (a unit a frame or more) the side that ship is coming
    // from: the nose, aimed ahead of such a ship, is on the side it is going to.
    const int near = wingman_in_the_way(craft);
    if (near >= 0 && near != w.break_from) {
        const vec toward = unit30(minus(bodies[static_cast<std::size_t>(near)].at, me.at));
        const auto across = [&toward](const vec64& v) {
            const i64 along = mul30(v.x, toward.x) + mul30(v.y, toward.y) + mul30(v.z, toward.z);
            return vec64{v.x - mul30(along, toward.x), v.y - mul30(along, toward.y),
                         v.z - mul30(along, toward.z)};
        };
        vec64 side = across({me.facing[1], me.facing[4], me.facing[7]});
        if (near != 0) {
            const vec64 going = across(widen(velocity_of(bodies[static_cast<std::size_t>(near)])));
            if (length(going) >= i64{1} << fine_shift)
                side = widen(unit30({-going.x, -going.y, -going.z}));
        }
        constexpr i64 slight = i64{1} << 27; // (an eighth: it is flying all but straight at it)
        if (length(side) < slight)
            side = across({me.facing[0], me.facing[3], me.facing[6]});
        const vec to_side = unit30(side);
        w.away = unit30({static_cast<i64>(to_side.x) - toward.x / 2,
                         static_cast<i64>(to_side.y) - toward.y / 2,
                         static_cast<i64>(to_side.z) - toward.z / 2});
        w.break_left = wingman_break_frames;
        w.break_from = near;
    }
    // (Its room: three times the gap it keeps from the ship it broke off from. A ship that is
    // still in its way is not yet got clear of: closing fast, one is in the way from further off.)
    if (w.break_from >= 0) {
        const auto& from = bodies[static_cast<std::size_t>(w.break_from)];
        const i64 room = (length(minus(from.at, me.at)) >> fine_shift) - from.radius - me.radius;
        const i64 enough = i64{numbers_.wingman_clear} * (w.break_from == 0 ? 1 : 3);
        if (--w.break_left <= 0 || (room >= enough && near != w.break_from) ||
            (w.break_from != 0 && from.state() == 0))
            w.break_left = 0, w.break_from = -1;
    }

    // Where the target will be, seen from the craft, when a bolt reaches it.
    const vec64 d = minus(o.at, me.at);
    const vec theirs = velocity_of(o), ours = velocity_of(me);
    const i64 bolt = to_fine_speed(env_.numbers.bolt_speed);
    const i64 frames256 = bolt > 0 ? std::min<i64>(length(d) * 256 / bolt, 256 * 256) : 0;
    const bool carried = numbers_.shots_inherit_velocity != 0;
    const auto led = [&](i64 their, i64 our) {
        return (their - (carried ? our : 0)) * frames256 / 256 * numbers_.wingman_lead / 100;
    };
    body mark;
    mark.at = held_in_world(
        plus(widen(o.at), {led(theirs.x, ours.x), led(theirs.y, ours.y), led(theirs.z, ours.z)}));
    const auto aim = aim_between(me.at, me.facing, 0, mark);
    const auto short_way = [](std::int32_t turn) {
        return std::int32_t{static_cast<std::int16_t>(static_cast<std::uint16_t>(turn))};
    };
    const std::int32_t off_yaw = short_way(aim.yaw_error + w.off_yaw);
    const std::int32_t off_pitch = short_way(aim.pitch_error + w.off_pitch);

    std::int32_t yaw = off_yaw, pitch = off_pitch;
    const std::int32_t top = me.top_speed > 0 ? me.top_speed : 255;
    const std::int32_t fast =
        numbers_.wingman_speed > 0 ? std::min(numbers_.wingman_speed, top) : top;
    std::int32_t speed = fast;
    const bool breaking = w.break_from >= 0;
    if (breaking) {
        body to;
        constexpr i64 far = i64{4000} << fine_shift;
        to.at = held_in_world(
            plus(widen(me.at), {mul30(far, w.away.x), mul30(far, w.away.y), mul30(far, w.away.z)}));
        const auto a = aim_between(me.at, me.facing, 0, to);
        yaw = a.yaw_error, pitch = a.pitch_error;
    } else {
        // (Going to it, round the ship's hull if that lies between.)
        const auto& tug = bodies[0];
        body to;
        to.at = round_the_hull(me.at, mark.at, tug,
                               (static_cast<i64>(std::max(tug.radius, 1)) * 5 / 4) << fine_shift);
        if (to.at.x != mark.at.x || to.at.y != mark.at.y || to.at.z != mark.at.z) {
            const auto a = aim_between(me.at, me.facing, 0, to);
            yaw = a.yaw_error, pitch = a.pitch_error;
        }
        // (Near enough to fire it eases off, to have the target in front of it for longer.)
        if (gap < numbers_.wingman_fire_range / 2)
            speed = std::max(fast / 2, 1);
    }
    const std::int32_t turn = numbers_.wingman_turn;
    const std::int32_t ticks = std::max(1, env_.frame_ticks);
    me.want_yaw = std::clamp(yaw, -turn, turn) * ticks;
    me.want_pitch = std::clamp(pitch, -turn, turn) * ticks;
    const std::int32_t step =
        at_pace(at_pace(wingman_speed_step, numbers_.ship_speed_percent), numbers_.pace_percent);
    me.speed =
        me.speed < speed ? std::min(speed, me.speed + step) : std::max(speed, me.speed - step);

    if (breaking || settling || gap > numbers_.wingman_fire_range)
        return -1;
    const std::int32_t within = numbers_.wingman_fire_within;
    return std::abs(off_yaw) <= within && std::abs(off_pitch) <= within ? want : -1;
}

int wide_world::fire_main_gun(int damage) {
    const int n = allocate();
    if (n < 0)
        return -1;
    if (held)
        return -1;
    auto& b = bodies[static_cast<std::size_t>(n)];
    const auto& p = bodies[0];
    b.set_facing(p.facing);
    b.at = b.previous = placed(
        p, eye_offset[0], static_cast<i64>(eye_offset[1]) + env_.numbers.gun_ahead, eye_offset[2]);
    b.set_state(0x101);
    b.model = 4;
    b.kind = 0;
    b.speed = env_.numbers.gun_speed;
    b.damage_dealt = damage;
    b.radius = env_.numbers.gun_radius;
    b.timer = env_.frame_ticks * env_.numbers.gun_life_ticks;
    fired_now = true;
    alarm_frames = env_.frame_ticks * env_.numbers.gun_alarm_ticks;
    recoil_from(0, n);
    emit(event::kind::sound, 6);
    return n;
}

void wide_world::fire_cannon(int index, int side, int range, bool heavy) {
    const int n = fire_bolt(index, side, range,
                            heavy ? env_.numbers.heavy_cannon_damage : env_.numbers.cannon_damage,
                            env_.frame_ticks + env_.numbers.cannon_life_extra);
    if (n < 0 || !env_.options.turned_cannon_bolts)
        return;
    auto& s = bodies[static_cast<std::size_t>(n)];
    auto quarter_roll = [&s]() { s.set_facing(turned(s.facing, 0, 0, angle{1} << 30)); };
    if (heavy) {
        s.model = 0x11;
        quarter_roll();
    }
    if (side & 2)
        quarter_roll();
}

void wide_world::fire_blasters(int index, int count_of, int range) {
    // (The barrels fire together: every bolt of a volley takes the velocity the craft had before
    // it, not what the recoil of the bolts made before it in the list has left.)
    const vec before = velocity_of(bodies[static_cast<std::size_t>(index)]);
    // (A craft's bolts may be lighter than the guns' of a ship: their own mass is what the craft
    // takes back and what they give what they strike.)
    const std::int32_t mass =
        bodies[static_cast<std::size_t>(index)].category == 3 ? numbers_.blaster_bolt_mass : 0;
    for (int side = 0; side < count_of; ++side) {
        const int n = fire_bolt(index, side, range, env_.numbers.blaster_damage,
                                env_.frame_ticks + env_.numbers.blaster_life_extra, mass);
        if (n >= 0 && numbers_.shots_inherit_velocity != 0)
            bodies[static_cast<std::size_t>(n)].drift = before;
    }
}

/// One bolt from a barrel of the craft at `index`, aimed to cross its line of fire `range` ahead.
int wide_world::fire_bolt(int index, int side, int range, std::int32_t damage, std::int32_t life,
                          std::int32_t mass) {
    const int n = allocate();
    if (n < 0)
        return -1;
    auto& s = bodies[static_cast<std::size_t>(n)];
    const auto& p = bodies[static_cast<std::size_t>(index)];
    s.set_state(0x101);
    s.model = 3;
    s.speed = env_.numbers.bolt_speed;
    s.turn_rate = env_.numbers.bolt_turn_rate;
    s.timer = life;
    s.radius = env_.numbers.bolt_radius;
    s.damage_dealt = damage;
    s.shot_mass = mass;
    s.kind = 0;
    const i64 lateral = (side & 1) == 0 ? env_.numbers.bolt_side : -env_.numbers.bolt_side;
    // The barrel's place in the craft's own axes: across, or (the lower pair) up.
    const i64 ox = (side & 2) == 0 ? lateral : 0, oz = (side & 2) == 0 ? 0 : lateral;
    s.at = s.previous = placed(p, ox, 0, oz);
    s.set_facing(p.facing);
    // (The turret, the second body, has no way of its own: it goes as the ship does, whichever
    // way it looks.)
    if (numbers_.shots_inherit_velocity != 0)
        s.drift = velocity_of(index == 1 ? bodies[0] : p);
    range = std::min(range, env_.numbers.bolt_range);
    // The way from the barrel to the point `range` ahead, in the craft's axes.
    const i64 tx = -ox, ty = range, tz = -oz;
    const auto level = static_cast<i64>(isqrt64(static_cast<std::uint64_t>(tx * tx + ty * ty)));
    const angle yaw = atan2_turn(ty, tx);
    const angle pitch = atan2_turn(level, tz);
    s.set_facing(turned(turned(s.facing, yaw, 0, 0), 0, pitch, 0));
    recoil_from(index, n);
    emit(event::kind::sound, 3);
    return n;
}

int wide_world::take_back_unguided(std::array<int, weapon_stats::types>* by_type) {
    int taken = 0;
    for (int k = static_cast<int>(unguided.size()) - 1; k >= 0; --k) {
        if (k >= static_cast<int>(unguided.size()))
            continue;
        const int kind =
            bodies[static_cast<std::size_t>(unguided[static_cast<std::size_t>(k)])].launch_type;
        if (by_type && kind >= 0 && kind < weapon_stats::types)
            ++(*by_type)[static_cast<std::size_t>(kind)];
        remove(unguided[static_cast<std::size_t>(k)]);
        ++taken;
    }
    return taken;
}

// ---- shots -----------------------------------------------------------------------------------

/// A shot's frame: homing, whatever its path of the frame meets, and the end of its life.
void wide_world::shot_step(int index) {
    auto& self = bodies[static_cast<std::size_t>(index)];
    if (self.kind != 0 && self.recall == 0) {
        const bool of_a_kind =
            env_.weapons && self.launch_type >= 0 && self.launch_type < env_.weapons->count;
        const auto kind = of_a_kind ? static_cast<std::size_t>(self.launch_type) : std::size_t{0};
        // (A launched craft's timer starts at -1 and goes down a frame at a time: what is below
        // that is how long it has flown.)
        if (!of_a_kind || -1 - self.timer >= env_.weapons->steer_after[kind]) {
            const auto a = aim_at(index, std::max<int>(self.target, 0));
            const int gain = of_a_kind ? env_.weapons->turn_gain[kind] : 1;
            self.want_pitch = a.pitch_error * gain;
            self.want_yaw = a.yaw_error * gain;
        }
    }
    bool stop = false, pushed = false;
    for (int i = 0; i < count && !stop; ++i) {
        auto& other = bodies[static_cast<std::size_t>(i)];
        if (other.state() == 0 || i == index || (other.owner & 0x80) || other.category == 1 ||
            other.category == 8 || other.owner == self.owner)
            continue;
        // The shot's path of the frame as seen from what it may hit: where it started relative to
        // the target's start, set in the target's place now.
        const auto& s = shape_of_body(i);
        const i64 reach = s.bound + static_cast<i64>(self.radius) * 256 + 1;
        const vec64 relative_from = minus(self.previous, other.previous);
        const vec from = held_in_world(plus(relative_from, widen(other.at)));
        const vec to = self.at;
        auto outside = [&](i64 lo, i64 hi, i64 c) { return c + reach < lo || c - reach > hi; };
        if (outside(std::min(from.x, to.x), std::max(from.x, to.x), other.at.x) ||
            outside(std::min(from.y, to.y), std::max(from.y, to.y), other.at.y) ||
            outside(std::min(from.z, to.z), std::max(from.z, to.z), other.at.z))
            continue;
        const auto hit = segment(from, to, self.radius * 256, s, pose_of(i));
        if (!hit.hit)
            continue;
        self.timer = 1;
        if (!pushed) {
            pushed = true;
            shot_strikes(index, i, from, to, hit.t);
        }
        using weapon = combat::strike::weapon;
        using result = combat::strike::result;
        const weapon how = self.category == 1 ? weapon::bolt : weapon::missile;
        const vec struck_at = along_path(from, to, hit.t);
        if (i == 0) {
            const vec64 local = unrotate(other.facing, minus(self.previous, other.at));
            cause_ = {true,
                      how,
                      index,
                      hit.box,
                      struck_at,
                      {self.facing[1], self.facing[4], self.facing[7]},
                      shot_mass_milli(self) > 0};
            hit_player(self.damage_dealt, signed16(atan2_turn(local.y, local.x)));
            cause_ = {};
        } else if (i > 1) {
            const bool damageable = other.weapons == 0 || other.owner == 1 || self.category != 1;
            if (damageable) {
                if (index == viewpoint && self.category == 2) {
                    // The missile the player is flying has hit: the view goes back to the ship.
                    last_struck = viewpoint;
                    viewpoint = 0;
                    emit(event::kind::missile_struck);
                }
                other.damage_taken += self.damage_dealt;
                const i64 limit = static_cast<i64>(other.hull) * env_.numbers.damage_per_hull;
                const bool gone = limit <= other.damage_taken;
                if (gone && i == viewpoint) {
                    record_strike(how, result::hull, i, index, struck_at, self.damage_dealt,
                                  hit.box);
                    other.owner |= 0x80;
                    other.timer = env_.frame_ticks;
                    other.flash = static_cast<std::uint8_t>(env_.frame_ticks);
                } else if (gone) {
                    record_strike(how, result::hull, i, index, struck_at, self.damage_dealt,
                                  hit.box);
                    // (Where several species fight, one's shot may destroy another's ship.)
                    crossfire = !env_.allies.empty() && is_enemy(self.owner) &&
                                is_enemy(other.owner);
                    explode(i);
                    emit_destroyed(i);
                    if (other.category != 7) {
                        remove(i);
                        stop = true;
                    } else {
                        other.owner |= 0x80;
                    }
                    crossfire = false;
                } else if (self.state() == 0x101) {
                    if (env_.numbers.heavy_hit < self.damage_dealt) {
                        record_strike(how, result::hull, i, index, struck_at, self.damage_dealt,
                                      hit.box);
                        other.flash = static_cast<std::uint8_t>(env_.frame_ticks >> 1);
                    } else if (other.hull < env_.numbers.armour_hull) {
                        record_strike(how, result::hull, i, index, struck_at, self.damage_dealt,
                                      hit.box);
                        // A glancing hit turns the bolt into a spark that tumbles away.
                        self.set_state(0x8001);
                        self.model = 5;
                        self.timer = env_.numbers.spark_life;
                        self.speed = env_.numbers.spark_speed;
                        const auto h = static_cast<angle>(env_.rng->next15() << 1) << 16;
                        const auto p = static_cast<angle>(env_.rng->next15() << 1) << 16;
                        const auto r = static_cast<angle>(env_.rng->next15() << 1) << 16;
                        self.set_angles(h, p, r);
                        emit(event::kind::sound, 0xc);
                    } else {
                        record_strike(how, result::turned, i, index, struck_at, 0, hit.box);
                        other.damage_taken -= self.damage_dealt; // armour: no damage
                    }
                } else if (self.state() == 0x102) {
                    record_strike(how, result::hull, i, index, struck_at, self.damage_dealt,
                                  hit.box);
                    explode(index); // a missile bursts on what it does not destroy
                    stop = true;
                }
            } else {
                record_strike(how, result::shield, i, index, struck_at, 0, hit.box);
                other.flash = static_cast<std::uint8_t>(-env_.frame_ticks >> 1);
            }
        }
    }
    --self.timer;
    if (self.timer == 0)
        remove(index);
}

// ---- turrets ---------------------------------------------------------------------------------

namespace {

/// Whether the part `self` can reach `target`: within `top_speed * 16` units of its surface (plus
/// both radii) and in front of its nose by a cosine above `turn_rate` (Q15). The flat world's
/// `in_line_of_fire`, with exact distances.
///
/// Bounds: `top_speed` is at most 2^20 (a field of the script) and a radius 2^18, so the reach is
/// below 2^25 units, 2^33 fine units; the places are within 2^30 fine units, so every difference is
/// below 2^31, the sums of three products below 2^33 and `along * 32768` below 2^48.
bool turret_reaches(const body& self, const body& target) {
    const i64 reach =
        (static_cast<i64>(std::max(self.top_speed, 0)) * 16 + target.radius + self.radius)
        << fine_shift;
    const vec64 d = minus(target.at, self.at);
    if (abs64(d.x) >= reach || abs64(d.y) >= reach || abs64(d.z) >= reach)
        return false;
    const i64 far = length(d);
    if (far >= reach)
        return false;
    // How far the target lies along the line of sight (the part's own nose).
    const i64 along =
        mul30(self.facing[1], d.x) + mul30(self.facing[4], d.y) + mul30(self.facing[7], d.z);
    if (-along >= far)
        return false;
    if (along < far && (along * 32768) / far <= self.turn_rate)
        return false;
    return true;
}

} // namespace

bool wide_world::turret_think(int index) {
    const i64 damage = numbers_.turret_damage;
    if (damage <= 0)
        return false;
    auto& rng = *env_.rng;
    auto& part = bodies[static_cast<std::size_t>(index)];
    int missile = -1;
    bool engage = false;
    if (part.target < 0 && (beat & 3) == 0) {
        for (int i = 0; i < count; ++i) {
            const auto& o = bodies[static_cast<std::size_t>(i)];
            if (o.state() != 0 && o.category > 1 && o.category < 4 && o.owner == 1 &&
                turret_reaches(part, o)) {
                part.target = i;
                missile = i;
                engage = true;
                break;
            }
        }
    }
    if (!engage && part.target >= 0 && beat != 0xFFFF &&
        (static_cast<std::uint8_t>(rng.next15()) & 1) == (beat & 1)) {
        missile = part.target;
        if (!turret_reaches(part, bodies[static_cast<std::size_t>(missile)])) {
            part.target = -1;
            return false;
        }
        engage = true;
    }
    if (!engage)
        return false;
    // One time in four a hit lands. (A ray on what the player flies is seen and heard.)
    const bool on_us = missile == viewpoint;
    if ((rng.next15() & 3) == 0) {
        auto& m = bodies[static_cast<std::size_t>(missile)];
        m.damage_taken = narrow(static_cast<i64>(m.damage_taken) + damage);
        record_strike(combat::strike::weapon::ray, combat::strike::result::hull, missile, index,
                      m.at, static_cast<int>(damage), -1);
        const i64 limit = static_cast<i64>(m.hull) * env_.numbers.damage_per_hull;
        if (limit <= m.damage_taken) {
            if (missile == viewpoint) {
                m.owner |= 0x80;
                m.timer = env_.frame_ticks;
                m.flash = static_cast<std::uint8_t>(env_.frame_ticks);
            } else {
                explode(missile);
                emit_destroyed(missile);
                remove(missile);
            }
            part.target = -1;
        }
        if (on_us) {
            ray = ray_struck;
            emit(event::kind::sound, 4);
        }
    } else if (on_us && !ray) {
        ray = index;
        emit(event::kind::sound, 4);
    }
    return true;
}

// ---- thinking --------------------------------------------------------------------------------

/// What each body decides and does in a frame, then the speeds chase what they are asked for.
void wide_world::think_all() {
    clear_lights();
    if (bumped_frames < 1000)
        ++bumped_frames;
    for (auto& r : rests_)
        --r.left;
    std::erase_if(rests_, [](const rest& r) { return r.left <= 0; });
    for (int i = 0; i < count; ++i) {
        auto& o = bodies[static_cast<std::size_t>(i)];
        if (numbers_.craft_station > 0 && i == viewpoint && i > 1 && o.category == 3)
            o.flown = 1;
        if (beat != 0xFFFF && (beat & 7) == 0 && o.owner == 1 && o.category > 1 && i > 1 &&
            o.recall == 0 && !keeps_station(i))
            come_home(i);
        if (o.state() == 0)
            continue;
        if (o.recall != 0 && !(o.owner & 0x80) && recall_step(i))
            continue;
        if (keeps_station(i))
            station_step(i);
        if (!(o.owner & 0x80)) {
            if (o.category < 3 && o.category != 0) {
                // (A missile being recalled is going home: it strikes nothing on the way and its
                // life does not run out, so it is taken aboard and never lost.)
                if (o.recall == 0)
                    shot_step(i);
            } else if (o.category >= 3 && o.owner >= 2 && enemy_ai) {
                enemy_ai(*this, i);
            } else if (o.category == 4 && o.owner == 1) {
                // The escape pod: when its time runs out the way home begins.
                if (--o.timer == 0) {
                    if (o.model == 13) {
                        probe_out = false;
                        emit(event::kind::probe_ready, i);
                        remove(i);
                    } else {
                        emit(event::kind::pod_ready, i);
                    }
                }
            }
        } else {
            --o.timer;
            if (o.timer == 0)
                remove(i);
        }
        auto& after = bodies[static_cast<std::size_t>(i)];
        if (after.state() != 0 && after.accel > 0 && !ship_by_thrust(i)) {
            // The speed chases what it is asked for. (A ship that flies by thrust has its velocity
            // moved by its engines in `move_all` instead.)
            if (after.speed < after.want_speed)
                after.speed = std::min(after.want_speed, after.speed + after.accel);
            else if (after.speed > after.want_speed)
                after.speed = std::max(after.want_speed, after.speed - after.accel);
        }
    }
}

/// The ship's fields come in, then the frame in the order the combat screen runs it.
void wide_world::step(const frame_input& in, const enemy_species* species) {
    shield_front = in.shield_front;
    shield_back = in.shield_back;
    shield_front_extra = in.shield_front_extra;
    shield_back_extra = in.shield_back_extra;
    fifth_group_third = in.fifth_group_third;
    approach.power = in.power;
    approach_step();
    advance_beat();
    move_all();
    spawn_debris();
    senses noticed;
    noticed.player_firing = alarm_frames != 0;
    noticed.may_dodge = fired_now;
    enemy_ai = [species, noticed](wide_world& w, int i) {
        if (species)
            wide_rules_of(*species).think_wide(w, i, noticed);
    };
    think_all();
    end_frame();
}

void wide_world::begin(const fight_setup& setup, const enemy_species* species) {
    eye_offset = {setup.eye[0], setup.eye[1], setup.eye[2]};
    damage_unit = setup.damage_unit;
    if (setup.answer)
        approach_answer = *setup.answer;
    scenery_ = 0;
    extras_.clear();
    spawn_player(*this);
    system_number = setup.system_number;
    level = setup.level;
    approach.treaty = setup.treaty;
    salvage = setup.salvage;
    ally_salvage = setup.ally_salvage;
    wrecks.clear();
    ran.clear();
    thinking = 0;
    if (setup.approach || setup.empty)
        phase = 0;
    if (!setup.empty && species)
        wide_rules_of(*species).spawn_wide(*this, setup.level);
}

std::optional<bump_record> wide_world::impact_of(int index) const {
    const auto& o = bodies.at(static_cast<std::size_t>(index));
    if (o.last_bump.frames < 0 || o.last_bump.frames > std::max(1, numbers_.bump_rest_frames))
        return std::nullopt;
    return o.last_bump;
}

// ---- the hash --------------------------------------------------------------------------------

namespace {
template <class T> void add(core::fnv1a& h, T value) {
    h.add_number(static_cast<std::uint64_t>(static_cast<std::int64_t>(value)));
}
void add(core::fnv1a& h, const vec& v) {
    add(h, v.x), add(h, v.y), add(h, v.z);
}
} // namespace

std::uint64_t wide_world::hash() const {
    core::fnv1a h;
    add(h, count), add(h, phase), add(h, viewpoint), add(h, score);
    add(h, bumped_by), add(h, bumped_frames);
    add(h, absorbed), add(h, over ? 1 : 0), add(h, demand_count), add(h, demand_clock);
    for (const auto& r : rests_)
        add(h, r.a), add(h, r.b), add(h, r.left);
    // (Only a window that has been paid into is told apart, so that the hash of a fight with no
    // cost is what it was.)
    for (const auto& r : rests_)
        if (r.costly)
            add(h, r.a), add(h, r.b), add(h, 1);
    if (!hold_player)
        add(h, 0x484F4C44); // (the player's hold is off)
    if (!assist_player && numbers_.thrust_accel > 0)
        add(h, 0x41535354); // (the player's flight assist is off)
    if (player_drive_percent != 100)
        add(h, 0x44525650), add(h, player_drive_percent);
    // (The thrusters' momentum, only where there is some, so that a fight without hashes as it
    // did.)
    for (const auto level : thruster_level_)
        if (level != 0)
            add(h, 0x54484C56), add(h, level);
    if (spool_level_ != 0)
        add(h, 0x53504C4C), add(h, spool_level_);
    for (const auto level : craft_level_)
        if (level != 0)
            add(h, 0x43544C56), add(h, level);
    if (craft_burst_.x != 0 || craft_burst_.y != 0 || craft_burst_.z != 0)
        add(h, 0x43425354), add(h, craft_burst_.x), add(h, craft_burst_.y), add(h, craft_burst_.z);
    if (burst_.x != 0 || burst_.y != 0 || burst_.z != 0)
        add(h, 0x42525354), add(h, burst_.x), add(h, burst_.y), add(h, burst_.z);
    // (Only a turret at work by itself is told apart, so that a fight without hashes as it did.)
    if (gunner_.laid)
        add(h, 0x474E4E52), add(h, gunner_.target), add(h, gunner_.yaw), add(h, gunner_.pitch),
            add(h, gunner_.off_yaw), add(h, gunner_.off_pitch), add(h, gunner_.error_left),
            add(h, gunner_.settle_left), add(h, gunner_.draws);
    // (The same for a fighter flying by itself.)
    if (wingman_.craft >= 0)
        add(h, 0x574E474D), add(h, wingman_.craft), add(h, wingman_.target),
            add(h, wingman_.off_yaw), add(h, wingman_.off_pitch), add(h, wingman_.error_left),
            add(h, wingman_.settle_left), add(h, wingman_.break_left), add(h, wingman_.break_from),
            add(h, wingman_.away.x), add(h, wingman_.away.y), add(h, wingman_.away.z),
            add(h, wingman_.draws);
    // (The same for the ship while the mind has it.)
    if (tug_.active || tug_.placed)
        add(h, 0x54554748), add(h, tug_.active ? 1 : 0), add(h, tug_.home), add(h, tug_.threat),
            add(h, tug_.seen), add(h, tug_.away), add(h, tug_.under_fire), add(h, tug_.alerted),
            add(h, tug_.fire_from), add(h, tug_.returning ? 1 : 0), add(h, tug_.draws);
    // (The sky is only told apart where there is some, so that a fight without hashes as it did.)
    for (const auto& b : sky_)
        add(h, b.at[0]), add(h, b.at[1]), add(h, b.at[2]), add(h, b.radius), add(h, b.mass),
            add(h, b.mass_shift);
    // (The same for a docking place's count of frames and whether the ship has docked.)
    for (const auto& [index, extra] : extras_)
        if (extra.dock)
            add(h, index), add(h, extra.held), add(h, extra.docked ? 1 : 0);
    for (const auto of : wrecks)
        add(h, 0x57524B), add(h, of);
    for (const auto of : ran)
        add(h, 0x52414E), add(h, of);
    for (int i = 0; i < count && i < capacity(); ++i) {
        const auto& o = bodies[static_cast<std::size_t>(i)];
        add(h, o.model), add(h, o.at), add(h, o.previous), add(h, o.drift);
        // (A body of scenery is only drawn as it faces: it is set from the pack's data, which a
        // machine may round as it will, and nothing in the fight reads it, so it is left out.)
        if (o.category != 8 || extras_.count(i) != 0)
            for (const auto m : o.facing)
                add(h, m);
        // (Only an aim that is not nothing is told apart, so that a fight with no hold hashes as it
        // did.)
        if (o.spin_aim.x != 0 || o.spin_aim.y != 0 || o.spin_aim.z != 0)
            add(h, o.spin_aim);
        // (Only a spin with a part below its units is told apart, and a body that has lost a
        // box, so that a fight without them hashes as it did.)
        if (o.spin_frac.x != 0 || o.spin_frac.y != 0 || o.spin_frac.z != 0)
            add(h, o.spin_frac);
        if (o.fall.x != 0 || o.fall.y != 0 || o.fall.z != 0)
            add(h, o.fall);
        if (o.parts_lost != 0)
            add(h, static_cast<std::int64_t>(o.parts_lost));
        // (The same for the part of the velocity gravity keeps below a fine unit.)
        if (o.drift_frac.x != 0 || o.drift_frac.y != 0 || o.drift_frac.z != 0)
            add(h, o.drift_frac);
        add(h, o.spin), add(h, o.speed), add(h, o.top_speed), add(h, o.want_speed), add(h, o.accel);
        add(h, o.step), add(h, o.want_yaw), add(h, o.want_pitch), add(h, o.turn_rate);
        add(h, o.bank_gain), add(h, o.bank_limit), add(h, o.bank);
        add(h, o.timer), add(h, o.cooldown), add(h, o.radius), add(h, o.damage_taken);
        add(h, o.damage_dealt), add(h, o.hull), add(h, o.mass), add(h, o.target);
        add(h, o.last_bump.strength), add(h, o.last_bump.other), add(h, o.last_bump.frames);
        add(h, o.category), add(h, o.owner), add(h, o.flag_36), add(h, o.mode), add(h, o.light);
        add(h, o.flash), add(h, o.weapons), add(h, o.kind), add(h, o.launch_type), add(h, o.grace);
        if (o.thrust_flight != 0) // (only a ship by thrust, so other fights hash the same)
            add(h, 0x54485253), add(h, o.thrust_flight);
        if (o.recall != 0) // (only a craft being recalled, so other fights hash as they did)
            add(h, o.recall), add(h, o.recall_stage);
        // (Only a craft that was flown and has been left: while it has the view the flag says
        // nothing the viewpoint does not.)
        if (o.flown != 0 && &o != &bodies[static_cast<std::size_t>(viewpoint)])
            add(h, o.flown);
        if (o.leash_told !=
            0) // (only a craft the player was told of, so other fights hash as they did)
            add(h, o.leash_told);
        if (o.eject !=
            0) // (only a craft being pushed out is told apart, so other fights hash as they did)
            add(h, o.eject);
        if (o.release_left != 0) { // (likewise, only a craft taking its push back)
            add(h, o.release_left);
            add(h, o.release_push.x), add(h, o.release_push.y), add(h, o.release_push.z);
        }
        if (o.shot_mass != 0) // (only a bolt with a mass of its own, so other fights hash the same)
            add(h, o.shot_mass);
        if (o.hold_mass != 0) // (the same for a ship's hold mass)
            add(h, o.hold_mass);
        for (const auto part : o.part_offset)
            add(h, part);
    }
    return h.value();
}

// ---- the player ------------------------------------------------------------------------------

void spawn_player(wide_world& w) {
    w.bodies.assign(w.bodies.size(), body{});
    w.count = 0;
    int n = w.allocate();
    auto& p = w.bodies[static_cast<std::size_t>(n)];
    p.model = 1;
    p.set_state(0x105);
    const auto& numbers = w.env().numbers;
    p.radius = numbers.player_radius;
    p.hull = numbers.player_hull;
    p.turn_rate = numbers.player_turn_rate;
    p.top_speed = numbers.player_top_speed;
    n = w.allocate();
    auto& cockpit = w.bodies[static_cast<std::size_t>(n)];
    cockpit.turn_rate = numbers.cockpit_turn_rate;
    cockpit.model = 0x80;
    cockpit.set_state(0x107);
}

} // namespace starspeed::games::combat::wide
