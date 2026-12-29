#include "games/wide/screens/cinematic_camera.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

using namespace combat::wide;

namespace {

using i64 = std::int64_t;
using u64 = std::uint64_t;

/// How far from the origin a place is held, in fine units: the world's edge and a half (as the
/// wide world holds its bodies).
constexpr i64 reach = (i64{1} << 30) + (i64{1} << 29);

/// How far into a hull, on its far side from the ship, a view's place is only just in it (and is
/// put just out of that side, where it would be out of the hull): 16 units, more than a ship rocks
/// in a tick.
constexpr i64 just_in = 16 * 256;
/// How fast a camera that was held short of a hull goes back to the view's place once nothing is
/// between that and the ship: 2,240 units a second (32 a tick at 70 ticks a second), in fine units.
constexpr i64 let_go_speed = i64{2240} * 256;
/// The way about the ship (none of the 27) of a camera put just out of a hull's far side.
constexpr int just_out = -2;

/// The most steps of a march along a line out of the hulls, before the camera is simply put beyond
/// all of them.
constexpr int march_steps_most = 512;

/// The ticks after which a chase's filter has settled for certain, in lags (a gap as large as the
/// world is down to the one unit a tick that finishes it in a little over five lags and a quarter,
/// for the place and for the attitude alike): a step of that many ticks or more gives the ship
/// itself, as the filter stepped one tick at a time would.
constexpr i64 settled_lags = 8;
/// Added to that, for a lag of next to nothing.
constexpr i64 settled_ticks_over = 64;

/// The most a ship may move in a tick, on any axis, and still be taken as flying (65536 fine units:
/// 256 units, 10 metres): a move of more than that is a ship set down elsewhere, not a speed, and
/// the chase follows it as a gap to close (as it always did).
constexpr i64 flying_most = i64{1} << 16;
/// The speed of the chase's estimate has this many bits after the point (fine units a tick).
constexpr int speed_bits = 16;
/// The most the ship's speed may change from one tick to the next and still be a change of speed:
/// 16 units a tick (Q16 fine units). A ship's drive changes its speed by a small part of a unit a
/// tick, and a blow by what it is flying at; more than this is a jump in one tick (a body pushed or
/// put elsewhere for a tick, a place the screen could not blend), and what is measured in that tick
/// is no speed to follow (though a speed far below the lead still cuts it).
constexpr i64 spike_most = (i64{16} * 256) << 16;
/// The most a ship may turn in a tick (a sixteenth of a turn) and still be taken as turning: more
/// is an attitude it was put in, and the chase follows it as a gap to close.
constexpr i64 turning_most = i64{1} << 28;
/// The turn rate's estimate has this many bits after the point (angle units a tick).
constexpr int turn_bits = 8;

i64 magnitude(i64 v) {
    return v < 0 ? -v : v;
}

i64 held(i64 v) {
    return std::clamp(v, -reach, reach);
}

vec64 widen(const vec& v) {
    return {v.x, v.y, v.z};
}

vec64 plus(const vec64& a, const vec64& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

vec64 minus(const vec64& a, const vec64& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

bool is_zero(const vec64& v) {
    return v.x == 0 && v.y == 0 && v.z == 0;
}

/// `v` with each part held within the world.
vec64 held_in(const vec64& v) {
    return {held(v.x), held(v.y), held(v.z)};
}

/// A place of 64 bits held within the world, as 32 bits.
vec in_world(const vec64& v) {
    return {static_cast<std::int32_t>(held(v.x)), static_cast<std::int32_t>(held(v.y)),
            static_cast<std::int32_t>(held(v.z))};
}

/// The view's place in whole units of the ship's axes, as fine units.
vec64 fine(const cinematic_point& p) {
    return {static_cast<i64>(p.x) * 256, static_cast<i64>(p.y) * 256, static_cast<i64>(p.z) * 256};
}

/// The turn of `degrees` whole degrees as a wide angle (2^32 to the turn).
angle degrees_angle(int degrees) {
    return static_cast<angle>(static_cast<std::uint32_t>(cinematic_turn_units(degrees)) << 16);
}

/// Column `c` of `m` (0 right, 1 ahead, 2 up).
vec column(const mat& m, int c) {
    return {m[static_cast<std::size_t>(c)], m[static_cast<std::size_t>(3 + c)],
            m[static_cast<std::size_t>(6 + c)]};
}

mat from_columns(const vec& right, const vec& ahead, const vec& up) {
    return {right.x, ahead.x, up.x, right.y, ahead.y, up.y, right.z, ahead.z, up.z};
}

i64 dot30(const vec64& a, const vec64& b) {
    return mul30(a.x, b.x) + mul30(a.y, b.y) + mul30(a.z, b.z);
}

vec64 cross30(const vec64& a, const vec64& b) {
    return {mul30(a.y, b.z) - mul30(a.z, b.y), mul30(a.z, b.x) - mul30(a.x, b.z),
            mul30(a.x, b.y) - mul30(a.y, b.x)};
}

/// `v` (a vector of any length, whole numbers) cut down until its largest part is below 2^30, the
/// way it points kept.
vec fitted(vec64 v) {
    while (std::max({magnitude(v.x), magnitude(v.y), magnitude(v.z)}) >= (i64{1} << 30))
        v = {v.x >> 1, v.y >> 1, v.z >> 1};
    return {static_cast<std::int32_t>(v.x), static_cast<std::int32_t>(v.y),
            static_cast<std::int32_t>(v.z)};
}

/// `v` turned about the unit vector `n` by `a` (the right-hand rule), all in Q30.
vec64 turned_about(const vec64& n, angle a, const vec64& v) {
    const i64 c = cos30(a), s = sin30(a);
    const i64 along = mul30(dot30(n, v), static_cast<i64>(one) - c);
    const vec64 side = cross30(n, v);
    return {mul30(v.x, c) + mul30(side.x, s) + mul30(n.x, along),
            mul30(v.y, c) + mul30(side.y, s) + mul30(n.y, along),
            mul30(v.z, c) + mul30(side.z, s) + mul30(n.z, along)};
}

/// `m` with its three columns turned about `n` by `a`.
mat turned_matrix(const mat& m, const vec64& n, angle a) {
    const auto turn = [&](int c) {
        const vec64 t = turned_about(n, a, widen(column(m, c)));
        return vec{static_cast<std::int32_t>(t.x), static_cast<std::int32_t>(t.y),
                   static_cast<std::int32_t>(t.z)};
    };
    return from_columns(turn(0), turn(1), turn(2));
}

/// The angle between two unit vectors (Q30), 0 to a half turn.
angle between(const vec64& a, const vec64& b) {
    return atan2_turn(dot30(a, b), length(cross30(a, b)));
}

/// The share (in 65536ths) of a gap that a filter of lag `lag` hundredths of a second closes in a
/// tick: the one with which (1 - share)^ticks is at most a sixty-fourth in the lag (the share is
/// 4.1589 / ticks, the natural logarithm of 64 over the lag, rounded up). A lag of 0 closes it all.
/// (ln 64 is 4.158883, and 65536 * 100 * ln 64 is 27255656.2, taken up to 27255657.)
u64 share_of(int lag, int rate) {
    if (lag <= 0)
        return 65536;
    const u64 per_hundred = static_cast<u64>(lag) * static_cast<u64>(rate);
    return std::min<u64>(65536, (27255657 + per_hundred - 1) / per_hundred);
}

/// The ticks of a lag of `lag` hundredths of a second, rounded up.
i64 lag_ticks(int lag, int rate) {
    return (static_cast<i64>(std::max(lag, 0)) * rate + 99) / 100;
}

/// A step of `gap` closed by `share` (65536ths), at least 1 and at most the gap itself.
i64 closing(i64 gap, u64 share) {
    const i64 step = static_cast<i64>((static_cast<u64>(magnitude(gap)) * share + 65535) >> 16);
    return gap < 0 ? -step : step;
}

/// A turn of `part` 65536ths of `whole`, rounded up (so that it is never less than a unit while
/// anything is left, and never more than `whole`).
angle part_of(angle whole, u64 share) {
    return static_cast<angle>((static_cast<u64>(whole) * share + 65535) >> 16);
}

/// `current` brought `share` of the way to `target`: the nose along the great circle between them
/// by that share of the angle that is left, then the twist about the nose by that share of the
/// angle that is left of it. Orthonormal when it comes out, and the target itself once it is near
/// enough for the rounding to matter.
mat eased(const mat& current, const mat& target, u64 share) {
    const vec a = column(current, 1), b = column(target, 1);
    const vec64 wa = widen(a), wb = widen(b);
    const i64 d = dot30(wa, wb);
    const vec64 c = cross30(wa, wb);
    const i64 s = length(c);
    const angle swing = atan2_turn(d, s);
    // The axis the nose turns about: the one that carries it to the target's, or, for a target
    // behind it (no one way is nearer), the ship's own up.
    const vec64 axis =
        (s >= 4096 || (s > 0 && d > 0)) ? widen(unit30(c)) : widen(column(current, 2));
    const angle first = part_of(swing, share);
    mat out = first != 0 ? turned_matrix(current, axis, first) : current;
    // What is left to twist about the nose, seen after the whole swing is done.
    const vec64 up_after = swing != 0 ? turned_about(axis, swing, widen(column(current, 2)))
                                      : widen(column(current, 2));
    const vec64 up_target = widen(column(target, 2));
    const angle twist =
        atan2_turn(dot30(up_after, up_target), dot30(cross30(up_after, up_target), wb));
    const auto signed_twist = static_cast<std::int32_t>(twist);
    const angle second = part_of(static_cast<angle>(magnitude(signed_twist)), share);
    if (second != 0)
        out = turned_matrix(out, widen(column(out, 1)),
                            signed_twist < 0 ? static_cast<angle>(0u - second) : second);
    out = orthonormal(out);
    bool near = true;
    for (std::size_t i = 0; i < 9; ++i)
        near = near && magnitude(static_cast<i64>(out[i]) - target[i]) <= 64;
    return near ? target : out;
}

/// The place the chase's filter is aimed at: the ship's, and on from it by what the filter would
/// trail behind a ship that flies at `speed` (Q16 fine units a tick) for ever: `speed` times
/// (1 - share) / share, the ticks of the lag. The filter then settles on the ship's own place
/// while the ship's speed holds, and trails it only while the speed changes. `share` of 65536
/// (no lag) puts it at the ship.
vec64 led_place(const vec64& ship, const vec64& speed, u64 share) {
    const auto lead = [&](i64 v) {
        const i64 whole = v * static_cast<i64>(65536 - share) / static_cast<i64>(share);
        // (Rounded to the nearest fine unit, half away from zero.)
        const i64 half = i64{1} << (speed_bits - 1);
        return (whole + (whole < 0 ? -half : half)) / (i64{1} << speed_bits);
    };
    return held_in({ship.x + lead(speed.x), ship.y + lead(speed.y), ship.z + lead(speed.z)});
}

/// The parts of `v` (Q16 fine units a tick) cut down to Q8, to be squared without overflow.
i64 coarse(i64 v) {
    return v / (i64{1} << 8);
}

/// Whether `mine` times the square of the length of `a` is more than `yours` times that of `b`
/// (both Q16 fine units a tick, or the turn's Q8 angle units): by default, whether `a` is more
/// than a quarter above `b` (that is, `b` is below four fifths of `a`), as 16 |a|^2 > 25 |b|^2.
bool well_above(const vec64& a, const vec64& b, i64 mine = 16, i64 yours = 25) {
    const auto square = [](const vec64& v) {
        return coarse(v.x) * coarse(v.x) + coarse(v.y) * coarse(v.y) + coarse(v.z) * coarse(v.z);
    };
    return mine * square(a) > yours * square(b);
}

/// Whether `a` and `b` (both Q16 fine units a tick) point more than 60 degrees apart: the product
/// of their parts is not above 0, or it is below half the product of their sizes. Nothing points
/// anywhere. (Taken to steps of 4 fine units a tick, so that the squares multiply in 64 bits.)
bool bent_sharply(const vec64& a, const vec64& b) {
    const auto part = [](i64 v) { return v / (i64{1} << 18); };
    const auto dot = [&](const vec64& u, const vec64& v) {
        return part(u.x) * part(v.x) + part(u.y) * part(v.y) + part(u.z) * part(v.z);
    };
    const i64 sa = dot(a, a), sb = dot(b, b);
    if (sa == 0 || sb == 0)
        return false;
    const i64 both = dot(a, b);
    return both <= 0 || 4 * both * both < sa * sb;
}

bool moving(const vec64& v) {
    return v.x != 0 || v.y != 0 || v.z != 0;
}

/// The turn that takes the attitude `a` to `b`, in the axes of `a`: the axis (Q30, `a`'s up for
/// none or a half turn) and the angle.
struct body_turn {
    vec64 axis;
    angle by = 0;
};

body_turn turn_between(const mat& a, const mat& b) {
    // (The matrix of the turn is the columns of `a` against the columns of `b`; its axis is its
    // antisymmetric part and its angle comes from that and its trace.)
    const auto r = [&](int i, int j) { return dot30(widen(column(a, i)), widen(column(b, j))); };
    const vec64 v{(r(2, 1) - r(1, 2)) / 2, (r(0, 2) - r(2, 0)) / 2, (r(1, 0) - r(0, 1)) / 2};
    const i64 cosine = (r(0, 0) + r(1, 1) + r(2, 2) - static_cast<i64>(one)) / 2;
    const i64 sine = length(v);
    if (sine == 0 && cosine > 0)
        return {widen(column(a, 2)), 0};
    return {sine > 0 ? widen(unit30(v)) : widen(column(a, 2)), atan2_turn(cosine, sine)};
}

/// A turn of `by` about `axis` (Q30), as a Q`turn_bits` rate vector: the axis scaled by the angle.
vec64 rate_of(const body_turn& t, i64 ticks) {
    const auto part = [&](i64 axis) {
        return axis * static_cast<i64>(t.by) / (i64{1} << (30 - turn_bits)) / ticks;
    };
    return {part(t.axis.x), part(t.axis.y), part(t.axis.z)};
}

/// The attitude `m` followed by what the filter would trail behind a ship that turns at `rate`
/// (Q8 angle units a tick, in the ship's own axes) for ever: the rate times (1 - share) / share
/// ticks, as a turn in the ship's axes. A rate of 0 (or no lag) is `m` itself.
mat led_attitude(const mat& m, const vec64& rate, u64 share) {
    const auto lead = [&](i64 v) {
        return v * static_cast<i64>(65536 - share) / static_cast<i64>(share);
    };
    const vec64 ahead{lead(rate.x), lead(rate.y), lead(rate.z)};
    const i64 size = length(ahead) >> turn_bits;
    if (size == 0)
        return m;
    const angle by = static_cast<angle>(std::min<i64>(size, i64{1} << 29));
    return multiply(m, turned_matrix(identity(), widen(unit30(ahead)), by));
}

/// The turn of an orbit: `degrees_per_second` of a turn each second for `elapsed` ticks, worked
/// out exactly (the product and the division in 128 bits), then taken as a part of a whole turn.
angle orbit_angle(int degrees_per_second, i64 elapsed, int rate) {
    const u64 whole = static_cast<u64>(magnitude(degrees_per_second)) * static_cast<u64>(elapsed);
    const auto turn =
        static_cast<angle>(mul_div(whole, u64{1} << 32, u64{360} * static_cast<u64>(rate)));
    return degrees_per_second < 0 ? static_cast<angle>(0u - turn) : turn;
}

/// `p` turned about the ship's up (heading counting from ahead to the right) or about its ahead
/// (a positive turn lowers the right side) by `a`.
vec64 orbited(cinematic_orbit_axis axis, angle a, const vec64& p) {
    const i64 c = cos30(a), s = sin30(a);
    if (axis == cinematic_orbit_axis::up)
        return {mul30(p.x, c) + mul30(p.y, s), mul30(p.y, c) - mul30(p.x, s), p.z};
    return {mul30(p.x, c) + mul30(p.z, s), p.y, mul30(p.z, c) - mul30(p.x, s)};
}

/// Where along its going and coming a drift is `elapsed` ticks after it began, in ticks from
/// the start (0 to `total`, the ticks of one way).
i64 drift_ticks(cinematic_drift_end then, i64 elapsed, i64 total) {
    switch (then) {
    case cinematic_drift_end::hold:
        return std::min(elapsed, total);
    case cinematic_drift_end::back:
        return elapsed <= total ? elapsed : std::max<i64>(0, 2 * total - elapsed);
    default: {
        const i64 phase = elapsed % (2 * total);
        return phase <= total ? phase : 2 * total - phase;
    }
    }
}

// ---- hulls ------------------------------------------------------------------------------------

/// How far along the unit vector `dir` (Q30, world axes) from `p` the camera is out of every box
/// of `h` (each grown by the clearance), counting from the first box it is in (the nearest way
/// out; with `farthest`, the farthest of the boxes it is in); 0 if it is in none. At least 1 when
/// it is in one.
i64 way_out(const camera_hull& h, const vec64& p, const vec64& dir, bool farthest = false) {
    const vec64 v = unrotate(h.facing, minus(p, widen(h.at)));
    const vec64 d = unrotate(h.facing, dir);
    i64 best = 0;
    if (h.shape != nullptr && !h.shape->boxes.empty()) {
        const i64 near = h.shape->bound + hull_clearance;
        if (magnitude(v.x) >= near || magnitude(v.y) >= near || magnitude(v.z) >= near)
            return 0;
        for (const auto& box : h.shape->boxes) {
            vec64 w = minus(v, widen(box.centre));
            vec64 e = d;
            if (box.turned) {
                w = unrotate(box.turn, w);
                e = unrotate(box.turn, e);
            }
            const std::array<i64, 3> half{static_cast<i64>(box.half.x) + hull_clearance,
                                          static_cast<i64>(box.half.y) + hull_clearance,
                                          static_cast<i64>(box.half.z) + hull_clearance};
            const std::array<i64, 3> in{w.x, w.y, w.z}, along{e.x, e.y, e.z};
            if (magnitude(in[0]) >= half[0] || magnitude(in[1]) >= half[1] ||
                magnitude(in[2]) >= half[2])
                continue;
            i64 t = std::numeric_limits<i64>::max();
            for (std::size_t k = 0; k < 3; ++k) {
                if (along[k] == 0)
                    continue;
                const i64 room = along[k] > 0 ? half[k] - in[k] : half[k] + in[k];
                // (In 64 bits where the room allows it, as `mul_div` would give it.)
                const u64 r = static_cast<u64>(room), a = static_cast<u64>(magnitude(along[k]));
                const u64 way = r < (u64{1} << 33) ? (r << 30) / a : mul_div(r, u64{1} << 30, a);
                t = std::min(t, static_cast<i64>(std::min<u64>(way, u64{1} << 62)));
            }
            t = std::max<i64>(t == std::numeric_limits<i64>::max() ? 1 : t, 1);
            best = best == 0 ? t : farthest ? std::max(best, t) : std::min(best, t);
        }
        return best;
    }
    const i64 r = std::min<i64>(static_cast<i64>(h.radius) * 256, i64{1} << 31) + hull_clearance;
    if (length(v) >= r)
        return 0;
    // Along the line v + t * d the sphere's far side is at -(v . d) + sqrt((v . d)^2 - v^2 + r^2).
    const i64 along = dot30(v, d);
    const i64 disc = along * along - (v.x * v.x + v.y * v.y + v.z * v.z) + r * r;
    const i64 root = static_cast<i64>(isqrt64(static_cast<u64>(std::max<i64>(disc, 0))));
    return std::max<i64>(root - along, 1);
}

struct marched {
    vec64 at;
    bool out = false;
};

/// `from` moved along `dir` (a unit vector, Q30) until it is out of every hull of `hulls` but the
/// pilot's own if `skip_own`, by the way out of the nearest box each time, and held within the
/// world after each move (so that where it ends is a place the camera can be at). Stops, not out,
/// after `limit` fine units of travel (a limit below 0: none), after `march_steps_most` steps, or
/// when the world's edge stops it altogether.
marched march(vec64 from, const vec64& dir, std::span<const camera_hull> hulls, bool skip_own,
              i64 limit) {
    i64 travelled = 0;
    for (int step = 0; step < march_steps_most; ++step) {
        i64 out = 0;
        for (const auto& h : hulls) {
            if (skip_own && h.own)
                continue;
            const i64 t = way_out(h, from, dir);
            if (t > 0 && (out == 0 || t < out))
                out = t;
        }
        if (out == 0)
            return {from, true};
        const i64 by = out + 1;
        if (limit >= 0 && travelled + by > limit)
            return {from, false};
        const vec64 moved = held_in(
            {from.x + mul30(dir.x, by), from.y + mul30(dir.y, by), from.z + mul30(dir.z, by)});
        if (moved == from) // against the world's edge, and going nowhere
            return {from, false};
        from = moved;
        travelled += by;
    }
    return {from, false};
}

/// Whether the camera at `p` is in any hull of `hulls`.
bool in_any(const vec64& p, const vec64& dir, std::span<const camera_hull> hulls) {
    for (const auto& h : hulls)
        if (way_out(h, p, dir) > 0)
            return true;
    return false;
}

/// The size of a hull: the radius of the sphere about its middle that holds it (fine units).
i64 size_of(const camera_hull& h) {
    return h.shape != nullptr && !h.shape->boxes.empty()
               ? h.shape->bound
               : std::min<i64>(static_cast<i64>(h.radius) * 256, i64{1} << 31);
}

/// Where along the unit vector `dir` (Q30, world axes) from `p` the line first comes into a box of
/// `h` (each grown by the clearance), in fine units: 0 if `p` is in one, and -1 if the line meets
/// none ahead of it within `within` fine units.
i64 way_in(const camera_hull& h, const vec64& p, const vec64& dir, i64 within) {
    const vec64 v = unrotate(h.facing, minus(p, widen(h.at)));
    // (A hull further off than that, by the sphere that holds it, is met nowhere within it.)
    const i64 reach = size_of(h) + hull_clearance;
    const i64 from_middle = length(v);
    if (from_middle - reach > within)
        return -1;
    const vec64 d = unrotate(h.facing, dir);
    if (h.shape == nullptr || h.shape->boxes.empty()) {
        if (from_middle < reach)
            return 0;
        // Along v + t * d the sphere's near side is at -(v . d) - sqrt(r^2 - q^2), q the line's
        // nearest distance from the middle (worked out by its length, not by squares that a place
        // far off would overflow).
        const i64 along = dot30(v, d);
        if (along >= 0)
            return -1;
        const i64 q =
            length({v.x - mul30(d.x, along), v.y - mul30(d.y, along), v.z - mul30(d.z, along)});
        if (q >= reach)
            return -1;
        const i64 enter =
            -along - static_cast<i64>(isqrt64(static_cast<u64>(reach * reach - q * q)));
        return enter <= within ? std::max<i64>(0, enter) : -1;
    }
    i64 best = -1;
    for (const auto& box : h.shape->boxes) {
        vec64 w = minus(v, widen(box.centre));
        // (First by the sphere that holds the box: a line that passes it, or meets it only behind
        // `p` or beyond `within`, meets the box nowhere that counts.)
        // (Squares in whole units, a unit over, so that they hold in 64 bits.)
        const auto units = [](i64 v) { return magnitude(v) / 256 + 1; };
        const i64 round =
            units(box.half.x) + units(box.half.y) + units(box.half.z) + 2 * hull_clearance / 256;
        const i64 ahead = -dot30(w, d);
        if (ahead / 256 + round < 0 || ahead / 256 - round > within / 256)
            continue;
        const i64 px = (w.x + mul30(d.x, ahead)) / 256, py = (w.y + mul30(d.y, ahead)) / 256,
                  pz = (w.z + mul30(d.z, ahead)) / 256;
        if (px * px + py * py + pz * pz > round * round)
            continue;
        vec64 e = d;
        if (box.turned) {
            w = unrotate(box.turn, w);
            e = unrotate(box.turn, e);
        }
        const std::array<i64, 3> half{static_cast<i64>(box.half.x) + hull_clearance,
                                      static_cast<i64>(box.half.y) + hull_clearance,
                                      static_cast<i64>(box.half.z) + hull_clearance};
        const std::array<i64, 3> in{w.x, w.y, w.z}, along{e.x, e.y, e.z};
        // (The slabs of the box: the line is in all three from `enter` to `leave`.)
        i64 enter = 0, leave = std::numeric_limits<i64>::max();
        bool misses = false;
        for (std::size_t k = 0; k < 3 && !misses; ++k) {
            if (along[k] == 0) {
                misses = magnitude(in[k]) >= half[k];
                continue;
            }
            // The distances to the near and the far face of the slab, along the line.
            const auto at = [&](i64 face) {
                const i64 gap = face - in[k];
                // (In 64 bits where the gap allows it, as `mul_div` would give it.)
                const u64 g = static_cast<u64>(magnitude(gap)),
                          a = static_cast<u64>(magnitude(along[k]));
                const u64 t = g < (u64{1} << 33) ? (g << 30) / a : mul_div(g, u64{1} << 30, a);
                const i64 held_t = static_cast<i64>(std::min<u64>(t, u64{1} << 62));
                return (gap < 0) != (along[k] < 0) ? -held_t : held_t;
            };
            const i64 a = at(-half[k]), b = at(half[k]);
            enter = std::max(enter, std::min(a, b));
            leave = std::min(leave, std::max(a, b));
            misses = leave <= enter;
        }
        if (!misses && enter <= within && (best < 0 || enter < best))
            best = enter;
    }
    return best;
}

/// How far along the unit vector `dir` from `p` (in it) the line is out of every box of `h`: the
/// way out of the boxes it is in (the farthest of them), again while that leaves it in another
/// (boxes that overlap), at most 64 times.
i64 out_of(const camera_hull& h, const vec64& p, const vec64& dir) {
    i64 t = 0;
    for (int step = 0; step < 64; ++step) {
        const vec64 at{p.x + mul30(dir.x, t), p.y + mul30(dir.y, t), p.z + mul30(dir.z, t)};
        const i64 out = way_out(h, at, dir, true);
        if (out == 0)
            return t;
        t += out + 1;
    }
    return t;
}

/// The nearest place to `wanted` about the ship when the line from the camera to the ship leaves
/// the other hulls only in the pilot's own (the ship is against a hull), or never (it is in one),
/// or comes near the pilot's own (see `kept_out`): out from the ship along the way to `wanted`
/// (way 0) and each of the 26 ways of its own axes (straight, and between them, turned as the
/// ship is; ways 1 to 26), the first place clear of every box of its own hull, then on along that
/// way, while it is clear, as far as `wanted` is from the ship. A way is taken only where the
/// place it first comes to clear of the ship is clear of every other hull too (nothing is between
/// it and the ship); failing every such way, a way along which a march out of every hull within as
/// far as `wanted` is (and twice the ship's size) gets out. Only the hulls whose bounding spheres
/// come within that reach of the ship are searched, but every place found is checked against
/// every hull. The nearest to `wanted` of the places found,
/// the first of them in the order above where two are as near; but the way `way` taken at the step
/// before, while it still gets out and is of the same kind and no more than the ship's size further
/// from `wanted` than the nearest, or the nearest is only a crack (clear for less than a quarter of
/// the ship's size beyond the ship): so that a ship that rocks against a wall does not make the
/// camera go to and fro between two ways. `way` is then the way taken (-1: none, when no way gets
/// out). With `line` false, way 0 is not tried.
std::optional<vec64> free_near(const vec64& wanted, const vec64& ship,
                               std::span<const camera_hull> all_hulls, int& way, bool line) {
    const camera_hull* own = nullptr;
    for (const auto& h : all_hulls)
        if (h.own)
            own = &h;
    const mat axes = own != nullptr ? own->facing : identity();
    const i64 own_size = own != nullptr ? size_of(*own) : 0;
    const i64 distance = length(minus(wanted, ship));
    std::array<vec64, 27> ways{};
    std::array<bool, 27> given{};
    if (line && !is_zero(minus(wanted, ship))) {
        ways[0] = widen(unit30(minus(wanted, ship)));
        given[0] = true;
    }
    std::size_t k = 1;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            for (int z = -1; z <= 1; ++z)
                if (x != 0 || y != 0 || z != 0) {
                    // (The way in the ship's own axes, its parts whole Q30 units, turned into the
                    // world's.)
                    ways[k] = widen(
                        unit30(rotate(axes, vec64{x * i64{one}, y * i64{one}, z * i64{one}})));
                    given[k++] = true;
                }
    struct found_way {
        vec64 at;
        i64 off = 0;
        bool seen = false, out = false;
        i64 room = 0; ///< how far it is clear along the way beyond its first clear place
    };
    std::array<found_way, 27> found{};
    // (Only the hulls that a place within that reach of the ship can be in or be stopped by.)
    const i64 reach = distance + 2 * own_size + 2 * hull_clearance + 2;
    std::vector<camera_hull> near_hulls;
    for (const auto& h : all_hulls)
        if (length(minus(widen(h.at), ship)) - size_of(h) - hull_clearance <= reach)
            near_hulls.push_back(h);
    const std::span<const camera_hull> hulls = near_hulls;
    int best = -1;
    std::array<bool, 27> blocked{};
    // First the ways along which nothing is against the ship; only if none of them gets out, a
    // march out through what is against it along the others.
    for (int pass = 0; pass < 2 && best < 0; ++pass)
        for (std::size_t i = 0; i < ways.size(); ++i) {
            if (!given[i] || (pass == 1 && !blocked[i]))
                continue;
            const vec64& dir = ways[i];
            // Clear of the ship's own hull first (of every box of it), then of the others.
            i64 t = 1;
            const bool seen = pass == 0;
            if (own != nullptr)
                t = out_of(*own, ship, dir) + 1;
            const auto at = [&](i64 by) {
                return held_in({ship.x + mul30(dir.x, by), ship.y + mul30(dir.y, by),
                                ship.z + mul30(dir.z, by)});
            };
            vec64 place = at(t);
            if (in_any(place, dir, hulls)) {
                if (pass == 0) {
                    blocked[i] = true;
                    continue;
                }
                // (Something is against the ship that way: out through it, if it is thin.)
                const auto marched_out = march(place, dir, hulls, false, distance + 2 * own_size);
                if (!marched_out.out)
                    continue;
                place = marched_out.at;
                t = length(minus(place, ship));
            }
            // On along the way as far as `wanted` is, up to the next hull.
            i64 room = 0;
            if (t < distance) {
                room = distance - t;
                for (const auto& h : hulls) {
                    if (h.own)
                        continue;
                    // (Two units short of it, so that the rounding of a turned box's sides does
                    // not put the place just inside it.)
                    const i64 in = way_in(h, place, dir, room);
                    if (in >= 0)
                        room = std::min(room, in - 512);
                }
                if (room > 0) {
                    const vec64 further = at(t + room);
                    if (!in_any(further, dir, hulls))
                        place = further;
                }
            }
            // (Against every hull, not only those of the search: a march out through what is
            // against the ship can end beyond its reach.)
            if (in_any(place, dir, all_hulls))
                continue;
            found[i] = {place, length(minus(place, wanted)), seen, true, room};
            if (best < 0 || found[i].off < found[static_cast<std::size_t>(best)].off)
                best = static_cast<int>(i);
        }
    if (best < 0) {
        way = -1;
        return std::nullopt;
    }
    if (way >= 0 && way < static_cast<int>(found.size())) {
        const auto& kept = found[static_cast<std::size_t>(way)];
        const auto& b = found[static_cast<std::size_t>(best)];
        // (Kept while it is no more than the ship's size worse; and a new way that is only a
        // crack, clear for less than a quarter of the ship's size beyond the ship, does not take
        // over from it.)
        if (kept.out &&
            ((kept.seen == b.seen && kept.off <= b.off + own_size) || b.room < own_size / 4))
            best = way;
    }
    way = best;
    return found[static_cast<std::size_t>(best)].at;
}

/// `p` moved along the line to `ship` out of every hull but the pilot's own, if that leaves it
/// clear of them all (the pilot's own too); none if not.
std::optional<vec64> towards_ship(const vec64& p, const vec64& ship,
                                  std::span<const camera_hull> hulls, const vec64& behind) {
    const vec64 to_ship = minus(ship, p);
    if (is_zero(to_ship))
        return std::nullopt;
    const auto out = march(p, widen(unit30(to_ship)), hulls, true, length(to_ship));
    if (out.out && !in_any(out.at, behind, hulls))
        return out.at;
    return std::nullopt;
}

/// The free place about the ship (`free_near`), keeping the way taken at the step before
/// (`before`) while it serves; `way` is the way taken.
std::optional<vec64> about_the_ship(const vec64& wanted, const vec64& ship,
                                    std::span<const camera_hull> hulls, int& way, int before,
                                    bool line) {
    int chosen = before;
    const auto near = free_near(wanted, ship, hulls, chosen, line);
    if (near)
        way = chosen;
    return near;
}

/// Whether a hull but the pilot's own is on the line from `ship`, which is in none of them, to
/// `camera`.
bool between_them(const vec64& camera, const vec64& ship, std::span<const camera_hull> hulls) {
    if (camera == ship)
        return false;
    const vec64 dir = widen(unit30(minus(camera, ship)));
    const i64 distance = length(minus(camera, ship));
    bool found = false;
    for (const auto& h : hulls)
        if (!h.own) {
            const i64 in = way_in(h, ship, dir, distance);
            if (in == 0)
                return false;
            found = found || in > 0;
        }
    return found;
}

/// The place the camera at `camera` is taken to so that it is out of every hull. Along the line
/// from `ship` to it, to just short of where that line first comes into a hull but the pilot's
/// own (so that nothing is between the camera and the ship). Where that place is clear of the
/// pilot's own hull by less than the ship's size, it is taken that share of the way towards the
/// nearest free place about the ship (`free_near`): none of it at the ship's size from the hull,
/// all of it at the hull (times the share of the ship's size, or of the room between the ship's
/// hull and the view's place where that is less, by which it was taken in: none where the view's
/// place is only just in the other hull), so a ship that comes up against a wall with the camera
/// between them takes it there smoothly and not in one step (where the straight way between the two
/// grazes a hull, the place on it is moved towards the ship out of that hull, and failing that it
/// is the free place). Where the line meets the other hull within the pilot's own (the ship is
/// against it), or the camera is in the pilot's own hull only, it is taken out along the line from
/// `ship` outwards, if that is no more than twice the ship's size and through no other hull; and
/// where that is not so, the nearest free place about the ship. Where the ship is itself in a hull,
/// the camera is first moved along the line to the ship until it is out of the hulls but the
/// pilot's own. Failing all that, along the line from `ship` outwards with no limit (`behind` if it
/// is at `ship`), through what is in the way, and if that does not do it either, out beyond them
/// all; every place held within the world. If the world's edge puts what that gives back into a
/// hull, the camera is marched the other way along the same line instead. Only a hull that holds
/// the whole line through the camera within the world (a sphere larger than the world, say) leaves
/// it in: it is then at the last place tried, inside, held within the world. `before` is the way
/// about the ship of the step before, and `way` is given this step's (`about_the_ship`). `held` is
/// whether the camera was short of a hull between it and the ship at the step before, and is given
/// whether it is now: one that was stays short of it while it is between them, also once `camera`
/// is out on its far side.
vec64 put_out(vec64 camera, const vec64& ship, const vec64& behind,
              std::span<const camera_hull> hulls, int& way, int before, bool& held) {
    const bool behind_it = std::exchange(held, false) && between_them(camera, ship, hulls);
    if (!behind_it && !in_any(camera, behind, hulls))
        return camera;
    const vec64 wanted = camera;
    const camera_hull* own = nullptr;
    for (const auto& h : hulls)
        if (h.own)
            own = &h;
    const i64 own_size = own != nullptr ? size_of(*own) : 0;
    // Only just in a hull, on its far side from the ship (out of it, out along the line from the
    // ship, within `just_in`, or twice that where it was so at the step before, so that a place
    // about that depth does not go to and fro): just out of it there, as a place a little further
    // out would be (it stays where it would be out of the hull, not beside the ship). (`way` is
    // then `just_out`.)
    if (!behind_it && camera != ship && own_size > 0) {
        const auto out = march(camera, widen(unit30(minus(camera, ship))), hulls, false,
                               before == just_out ? 2 * just_in : just_in);
        if (out.out) {
            way = just_out;
            return out.at;
        }
    }
    if (camera != ship) {
        const vec64 dir = widen(unit30(minus(wanted, ship)));
        const i64 distance = length(minus(wanted, ship));
        // Where the line from the ship first comes into another hull.
        i64 enter = -1;
        for (const auto& h : hulls) {
            if (h.own)
                continue;
            const i64 in = way_in(h, ship, dir, distance);
            if (in >= 0 && (enter < 0 || in < enter))
                enter = in;
        }
        if (enter == 0) {
            // (The ship is in that hull: out of it all along the line to the ship, as near the
            // camera as can be.)
            const auto found = march(camera, minus(vec64{}, dir), hulls, true, distance);
            if (found.out)
                camera = found.at;
        } else if (enter > 0) {
            held = true;
            // (Two units short of it, as `free_near` keeps.)
            const i64 short_of = std::max<i64>(enter - 512, 0);
            camera = held_in({ship.x + mul30(dir.x, short_of), ship.y + mul30(dir.y, short_of),
                              ship.z + mul30(dir.z, short_of)});
            const i64 own_out = own != nullptr ? out_of(*own, ship, dir) : 0;
            const i64 gap = own != nullptr ? short_of - own_out : own_size;
            if (gap <= 0) {
                // The ship is against the other hull that way: the free place, as the share of
                // the way to it came to all of it at the hull.
                if (const auto near = about_the_ship(wanted, ship, hulls, way, before, false))
                    return *near;
            } else if (!in_any(camera, behind, hulls)) {
                if (gap >= own_size)
                    return camera;
                // Within the ship's size of its own hull: that share of the way to the free
                // place (not along the line itself, where the camera is: the place it is to go
                // to once the ship's hull meets the other).
                const auto near = about_the_ship(wanted, ship, hulls, way, before, false);
                if (!near)
                    return camera;
                // (And no more than the share of the ship's size, or of the room between its
                // hull and where the view would have the camera if that is less, by which the
                // camera was taken in from there: none where the view's place is only just in the
                // hull, so that it is the same as the place just outside it.)
                const i64 room = std::max<i64>(1, std::min(own_size, distance - own_out));
                const i64 taken_in = std::min(distance - short_of, room);
                const i64 share =
                    (own_size - gap) * 65536 / own_size * std::max<i64>(taken_in, 0) / room;
                const auto part = [&](i64 from, i64 to) {
                    return from + (to - from) * share / 65536;
                };
                // (Held within the world before it is checked, as the camera will be.)
                const vec64 between = held_in(
                    {part(camera.x, near->x), part(camera.y, near->y), part(camera.z, near->z)});
                if (!in_any(between, behind, hulls))
                    return between;
                if (const auto out = towards_ship(between, ship, hulls, behind))
                    return *out;
                return *near;
            }
        }
    }
    if (!in_any(camera, behind, hulls))
        return camera;
    const vec64 away = minus(camera, ship);
    const vec64 outward = is_zero(away) ? behind : widen(unit30(away));
    // Out of the ship's own hull along the line from the ship, where that is all it takes (no
    // more than the ship's size, twice, of travel, and through no other hull): the camera then
    // stands just outside the ship.
    const i64 short_way = 2 * (own_size + hull_clearance) + 2;
    if (const auto near_own = march(camera, outward, hulls, false, short_way); near_own.out) {
        const i64 travelled = length(minus(near_own.at, camera));
        bool through = false;
        for (const auto& h : hulls)
            if (!h.own)
                through = through || way_in(h, camera, outward, travelled) >= 0;
        if (!through)
            return near_own.at;
    }
    if (const auto near = about_the_ship(wanted, ship, hulls, way, before, true))
        return *near;
    const auto found = march(camera, outward, hulls, false, -1);
    if (found.out)
        return found.at;
    // Beyond every hull's bounding sphere, on the line outwards from the ship.
    i64 beyond = hull_clearance + 1;
    for (const auto& h : hulls)
        beyond =
            std::max(beyond, length(minus(ship, widen(h.at))) + size_of(h) + hull_clearance + 1);
    const vec64 far_out =
        held_in({ship.x + mul30(outward.x, beyond), ship.y + mul30(outward.y, beyond),
                 ship.z + mul30(outward.z, beyond)});
    if (!in_any(far_out, behind, hulls))
        return far_out;
    // The world's edge has put it back in a hull: the other way, from where it was.
    const vec64 inward{-outward.x, -outward.y, -outward.z};
    const auto other = march(camera, inward, hulls, false, -1);
    return other.out ? other.at : far_out;
}

/// `put_out`, with the way about the ship taken at the step before (`way`, -1 for none) and
/// whether the camera was held short of a hull there, which are then this step's.
vec64 kept_out(const vec64& camera, const vec64& ship, const vec64& behind,
               std::span<const camera_hull> hulls, int& way, bool& held) {
    const int before = std::exchange(way, -1);
    return put_out(camera, ship, behind, hulls, way, before, held);
}

/// The wobble of a blow: a fixed pattern for each of yaw, pitch and roll, in quarters of the
/// size; nothing in it is random.
constexpr std::array<int, 8> wobble_yaw{3, -4, 2, -1, -3, 4, -2, 1};
constexpr std::array<int, 8> wobble_pitch{-2, 3, -4, 1, 2, -3, 4, -1};
constexpr std::array<int, 8> wobble_roll{1, -2, 3, -4, -1, 2, -3, 4};

/// The size of the strongest blow's wobble: half a degree (91 of the 65536 to the turn units).
constexpr i64 wobble_most = i64{91} << 16;

} // namespace

int hull_holding(const combat::wide::vec& at, std::span<const camera_hull> hulls) {
    // (Whether a place is in a box does not hang on the way out asked for.)
    const vec64 up{0, 0, i64{1} << 30};
    for (std::size_t i = 0; i < hulls.size(); ++i)
        if (way_out(hulls[i], widen(at), up) > 0)
            return static_cast<int>(i);
    return -1;
}

int cinematic_focal(int fov, int across) {
    // The projection puts a point at (side / depth) * focal / 2 from the middle, so the half width
    // of the picture is tan(fov / 2) * focal / 2: focal = across / tan(fov / 2).
    const angle half = degrees_angle(std::clamp(fov, 1, 179)) / 2;
    const i64 sine = std::max<i64>(1, sin30(half));
    const i64 focal = static_cast<i64>(std::max(across, 1)) * cos30(half) / sine;
    return static_cast<int>(std::clamp<i64>(focal, 64, 8192));
}

void cinematic_camera::reset(const cinematic_view& view, int tick0, int ticks_per_second) {
    view_ = view;
    tick0_ = tick0;
    rate_ = std::max(1, ticks_per_second);
    ready_ = false;
    placed_ = false;
    last_tick_ = tick0;
    eye_ = eye_before_ = {};
    lag_at_ = {};
    lag_att_ = identity();
    prev_at_ = {};
    speed_ = measured_ = {};
    measured_known_ = false;
    speed_state_ = turn_state_ = lead_state::fresh;
    prev_att_ = identity();
    turn_lead_ = {};
    fly_at_ = {};
    way_ = -1, held_ = false, short_by_ = {};
}

void cinematic_camera::start(const camera_snapshot& now) {
    lag_at_ = widen(now.at);
    lag_att_ = now.facing;
    prev_at_ = lag_at_;
    speed_ = measured_ = {};
    measured_known_ = false;
    // (A view that begins in the ticks the ship is drawn standing after a page or the pause takes
    // no speed from them: its leads are taken from the first tick the ship moves.)
    speed_state_ = turn_state_ = now.resumed ? lead_state::covered : lead_state::fresh;
    prev_att_ = now.facing;
    turn_lead_ = {};
    placed_ = false;
    way_ = -1, held_ = false, short_by_ = {};
    last_tick_ = now.tick;
    ready_ = true;
}

void cinematic_camera::ease(const camera_snapshot& now) {
    if (now.tick < last_tick_) { // gone back (a replay run again): begin again at the ship
        start(now);
        return;
    }
    const i64 ticks = static_cast<i64>(now.tick) - last_tick_;
    const vec64 ship = widen(now.at);
    // How the ship has moved in the ticks since the last step, a tick's share of it (Q16): a speed
    // if it is one a ship flies at, and else the ship was set down elsewhere (no speed at all).
    bool flying = false, jumped = false;
    vec64 speed, moved;
    if (ticks > 0) {
        moved = minus(ship, prev_at_);
        flying = std::max({magnitude(moved.x), magnitude(moved.y), magnitude(moved.z)}) <=
                 flying_most * ticks;
        if (flying) {
            speed = {(moved.x << speed_bits) / ticks, (moved.y << speed_bits) / ticks,
                     (moved.z << speed_bits) / ticks};
            const vec64 change = minus(speed, measured_);
            jumped = measured_known_ && std::max({magnitude(change.x), magnitude(change.y),
                                                  magnitude(change.z)}) > spike_most;
            measured_ = speed;
        }
        measured_known_ = flying;
        prev_at_ = ship;
    }
    // The same for the attitude: how much it turned about its own axes in a tick.
    bool turning = false;
    vec64 rate;
    body_turn turn;
    if (ticks > 0) {
        turn = turn_between(prev_att_, now.facing);
        turning = static_cast<i64>(turn.by) <= turning_most * ticks;
        if (turning)
            rate = rate_of(turn, ticks);
        prev_att_ = now.facing;
    }
    if (now.resumed && ticks > 0) {
        // (Time went by with the ship drawn standing, and what it moved by when it was drawn again
        // is no speed: the camera is moved on by it, however far (it is time that was not seen,
        // not a ship set down in sight), keeping its place from the ship, and the leads are taken
        // afresh from the first tick the ship moves.)
        lag_at_ = held_in(plus(lag_at_, moved));
        lag_att_ = multiply(lag_att_, turned_matrix(identity(), turn.axis, turn.by));
        flying = turning = false;
        measured_known_ = false;
        speed_ = turn_lead_ = {};
        speed_state_ = turn_state_ = lead_state::covered;
    } else if (ticks > 0) {
        // (A ship set down has no speed and no turn to lead on: the leads of before are dropped.)
        if (!flying) {
            speed_ = {};
            speed_state_ = lead_state::fresh;
        }
        if (!turning) {
            turn_lead_ = {};
            turn_state_ = lead_state::fresh;
        }
    }
    const i64 settled =
        settled_lags * lag_ticks(std::max(view_.motion.place_lag, view_.motion.turn_lag), rate_) +
        settled_ticks_over;
    if (ticks >= settled) { // long enough for the filter to have caught up with it entirely
        lag_at_ = ship;
        lag_att_ = now.facing;
        last_tick_ = now.tick;
        speed_ = turn_lead_ = {};
        speed_state_ = turn_state_ = lead_state::fresh; // (taken again from the next step)
        return;
    }
    const u64 place_share = share_of(view_.motion.place_lag, rate_);
    const u64 turn_share = share_of(view_.motion.turn_lag, rate_);
    for (i64 i = 0; i < ticks; ++i) {
        if (flying)
            follow_speed(speed, place_share, jumped);
        if (turning)
            follow_turn(rate, turn_share);
        const vec64 aim = led_place(ship, speed_, place_share);
        lag_at_ = {lag_at_.x + closing(aim.x - lag_at_.x, place_share),
                   lag_at_.y + closing(aim.y - lag_at_.y, place_share),
                   lag_at_.z + closing(aim.z - lag_at_.z, place_share)};
        lag_att_ = eased(lag_att_, led_attitude(now.facing, turn_lead_, turn_share), turn_share);
    }
    last_tick_ = now.tick;
}

void cinematic_camera::follow_speed(const vec64& speed, u64 share, bool jumped) {
    if (speed_state_ == lead_state::covered && !moving(speed))
        return; // (still: nothing yet to lead on)
    if (speed_state_ != lead_state::known) {
        speed_ = speed;
        speed_state_ = lead_state::known;
        return;
    }
    // The speed the filter is led by follows the ship's speed late (by the place's lag, a share of
    // the gap a tick), and at once where the ship slows by more than a fifth (the lead is more
    // than a quarter above the speed) or its course bends by more than 60 degrees: the camera then
    // keeps to the ship and does not run on past it. A speed that is a jump from the tick before is
    // not followed (it is no speed the ship flies at), but it still cuts the lead where it is far
    // below it or turned back (a dead stop from a great speed, a bounce).
    if (jumped) {
        if (well_above(speed_, speed) || bent_sharply(speed_, speed))
            speed_ = speed;
        return;
    }
    const auto follow = [&](i64 own, i64 towards) {
        const i64 gap = towards - own;
        const auto part = static_cast<i64>((static_cast<u64>(magnitude(gap)) * share) >> 16);
        return own + (gap < 0 ? -part : part);
    };
    speed_ = {follow(speed_.x, speed.x), follow(speed_.y, speed.y), follow(speed_.z, speed.z)};
    if (well_above(speed_, speed) || bent_sharply(speed_, speed))
        speed_ = speed;
}

void cinematic_camera::follow_turn(const vec64& rate, u64 share) {
    if (turn_state_ == lead_state::covered && !moving(rate))
        return;
    if (turn_state_ != lead_state::known) {
        turn_lead_ = rate;
        turn_state_ = lead_state::known;
        return;
    }
    // The ship's turn is smooth from tick to tick (the screen draws it between the fight's frames),
    // so the lead follows the rate of the tick, quickly (a quarter of the turn's lag), and at once
    // where the turn slows by more than a fifth: a turn that stops leaves the camera on the ship.
    const u64 quick = std::min<u64>(share * 4, 65536);
    const auto toward = [&](i64 own, i64 goal) {
        const i64 gap = goal - own;
        const auto part = static_cast<i64>((static_cast<u64>(magnitude(gap)) * quick) >> 16);
        return own + (gap < 0 ? -part : part);
    };
    turn_lead_ = {toward(turn_lead_.x, rate.x), toward(turn_lead_.y, rate.y),
                  toward(turn_lead_.z, rate.z)};
    if (well_above(turn_lead_, rate))
        turn_lead_ = rate;
}

void cinematic_camera::step(const camera_snapshot& now) {
    // (The eye of the step before, which a picture drawn between the two steps is blended from;
    // none at the first step.)
    const bool had_eye = ready_;
    const i64 gone = std::max<i64>(0, static_cast<i64>(now.tick) - last_tick_);
    eye_before_ = eye_;
    if (!ready_)
        start(now);
    else if (view_.motion.kind == cinematic_motion_kind::chase)
        ease(now);
    else
        last_tick_ = std::max(last_tick_, now.tick);

    const auto& motion = view_.motion;
    const i64 elapsed = std::max<i64>(0, static_cast<i64>(now.tick) - tick0_);
    const vec64 ship = widen(now.at);
    const vec64 back = widen(unit30(rotate(now.facing, {0, -(i64{1} << 30), 0})));

    // The frame the camera's place is measured in, its place in it and the point it aims at (in
    // it).
    frame f{ship, now.facing};
    vec64 place = fine(view_.at), aim = fine(view_.look_at);
    switch (motion.kind) {
    case cinematic_motion_kind::fixed:
        break;
    case cinematic_motion_kind::orbit:
        place = orbited(motion.axis, orbit_angle(motion.degrees_per_second, elapsed, rate_), place);
        break;
    case cinematic_motion_kind::drift: {
        const i64 total = std::max<i64>(1, static_cast<i64>(motion.seconds) * rate_);
        const i64 k = drift_ticks(motion.then, elapsed, total);
        const vec64 from = place, to = fine(motion.to);
        place = {from.x + (to.x - from.x) * k / total, from.y + (to.y - from.y) * k / total,
                 from.z + (to.z - from.z) * k / total};
        break;
    }
    case cinematic_motion_kind::chase:
        f = {lag_at_, lag_att_};
        break;
    case cinematic_motion_kind::flyby: {
        const i64 beyond = static_cast<i64>(motion.replace_beyond) * 256;
        if (!placed_ || length(minus(ship, fly_at_)) > beyond) {
            fly_at_ = widen(in_world(
                plus(ship, rotate(now.facing, fine({motion.side, motion.ahead, motion.up})))));
            placed_ = true;
        }
        f = {vec64{}, identity()};
        place = fly_at_;
        aim = plus(ship, rotate(now.facing, fine(view_.look_at)));
        break;
    }
    }

    // The camera's place in the world.
    const vec64 raw = plus(f.origin, rotate(f.att, place));
    const vec64 placed = widen(in_world(raw));
    vec64 camera = placed;

    // Framing the ship and its target together: the camera is drawn back until the angle between
    // the two is at most four fifths of the field of view.
    const bool framing = view_.frame == cinematic_frame::ship_and_target && now.target;
    vec64 target;
    if (framing) {
        target = widen(*now.target);
        const vec64 middle{(ship.x + target.x) >> 1, (ship.y + target.y) >> 1,
                           (ship.z + target.z) >> 1};
        const angle limit = degrees_angle(view_.fov) / 5 * 4;
        for (int i = 0; i < 48; ++i) {
            const vec64 to_ship = widen(unit30(minus(ship, camera)));
            const vec64 to_target = widen(unit30(minus(target, camera)));
            if (between(to_ship, to_target) <= limit)
                break;
            vec64 out = minus(camera, middle);
            if (is_zero(out))
                out = {back.x >> 22, back.y >> 22, back.z >> 22};
            const auto grown = [](i64 v) { return v + v / 4 + (v > 0) - (v < 0); };
            camera = widen(in_world(plus(middle, {grown(out.x), grown(out.y), grown(out.z)})));
        }
    }

    if (view_.avoid_hulls && !now.hulls.empty()) {
        const vec64 wanted = camera;
        camera = widen(in_world(kept_out(camera, ship, back, now.hulls, way_, held_)));
        if (held_)
            short_by_ = unrotate(now.facing, minus(camera, wanted));
        else if (!is_zero(short_by_)) {
            // (Nothing is between the view's place and the ship any more: back to it, not in one
            // step but at `let_go_speed`; at once where a hull is on that way, or where the view's
            // place is another altogether, and the way to it would lead further off than it is.)
            const i64 was = length(short_by_), left = was - let_go_speed * gone / rate_;
            // (One longer than 2^31 fine units, which only a view put elsewhere gives, is dropped:
            // the products below hold in 64 bits.)
            const bool near_enough = left > 0 && was < (i64{1} << 31);
            const auto part = [&](i64 v) { return near_enough ? v * left / was : 0; };
            short_by_ = {part(short_by_.x), part(short_by_.y), part(short_by_.z)};
            const vec64 on_its_way = held_in(plus(wanted, rotate(now.facing, short_by_)));
            if (camera == wanted &&
                length(minus(on_its_way, ship)) <= length(minus(wanted, ship)) &&
                !in_any(on_its_way, back, now.hulls) && !between_them(on_its_way, ship, now.hulls))
                camera = on_its_way;
            else
                short_by_ = {};
        }
    }

    // The way it looks, in the frame: at the aim point, or along the middle of the directions to
    // the ship and its target.
    // (Its place in the frame is the motion's own while nothing has moved it: working it back from
    // the world's whole fine units would put the aim out by a part in a hundred thousand.)
    const vec64 here =
        camera == placed && placed == raw ? place : unrotate(f.att, minus(camera, f.origin));
    vec64 along = minus(aim, here);
    if (now.aim && !framing)
        along = unrotate(f.att, minus(widen(*now.aim), camera));
    if (framing) {
        const vec64 to_ship = widen(unit30(minus(ship, camera)));
        const vec64 to_target = widen(unit30(minus(target, camera)));
        vec64 bisector = plus(to_ship, to_target);
        if (is_zero(bisector))
            bisector = cross30(to_ship, widen(column(now.facing, 2)));
        if (is_zero(bisector))
            bisector = cross30(to_ship, widen(column(now.facing, 0)));
        along = unrotate(f.att, widen(unit30(bisector)));
    }
    const angle roll = degrees_angle(view_.roll);
    const mat aimed = wide_world::aimed_eye(now.viewer, {}, fitted(along), roll).facing;
    mat facing = multiply(f.att, aimed);

    if (view_.shake > 0 && now.blow > 0) {
        const auto size = [&](const std::array<int, 8>& pattern) {
            const i64 quarters = pattern[static_cast<std::size_t>(now.tick) % pattern.size()];
            const i64 value =
                wobble_most * std::min(now.blow, 256) * view_.shake * quarters / (256 * 100 * 4);
            return static_cast<angle>(value);
        };
        facing =
            orthonormal(turned(facing, size(wobble_yaw), size(wobble_pitch), size(wobble_roll)));
    }

    eye_.viewer = now.viewer;
    eye_.at = in_world(camera);
    eye_.facing = facing;
    if (!had_eye)
        eye_before_ = eye_;
}

free_eye cinematic_camera::eye_between(std::int32_t part) const {
    if (part >= 65536 || eye_before_ == eye_ || eye_before_.viewer != eye_.viewer)
        return eye_;
    if (part <= 0)
        return eye_before_;
    // (A jump, a turn of more than a sixteenth of a turn, or an attitude that is no small step
    // from the last: the camera was put there, not moved, and is shown where it is.)
    const vec64 moved = minus(widen(eye_.at), widen(eye_before_.at));
    if (std::max({std::llabs(moved.x), std::llabs(moved.y), std::llabs(moved.z)}) > jump_fine)
        return eye_;
    i64 likeness = 0;
    for (std::size_t i = 0; i < 9; ++i)
        likeness += mul30(eye_before_.facing[i], eye_.facing[i]);
    if (likeness < turn_likeness_least)
        return eye_;
    const auto part_of = [part](std::int32_t from, std::int32_t to) {
        return static_cast<std::int32_t>(from + (static_cast<i64>(to) - from) * part / 65536);
    };
    free_eye out = eye_;
    out.at = {part_of(eye_before_.at.x, eye_.at.x), part_of(eye_before_.at.y, eye_.at.y),
              part_of(eye_before_.at.z, eye_.at.z)};
    if (eye_before_.facing != eye_.facing) {
        mat blended;
        for (std::size_t i = 0; i < 9; ++i)
            blended[i] = part_of(eye_before_.facing[i], eye_.facing[i]);
        out.facing = orthonormal(blended);
    }
    return out;
}

} // namespace starspeed::games::screens
