#include "games/common/combat/wide/contact.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

namespace starspeed::games::combat::wide {

namespace {

using i64 = std::int64_t;

/// 2^32 / (2 pi) rounded: the 2^32-turn units in a radian.
constexpr i64 turn_units_per_radian = 683565276;

/// A number held within `lo` to `hi`.
i64 clamp64(i64 v, i64 lo, i64 hi) {
    return std::min(std::max(v, lo), hi);
}

/// `n / d` for `d` above 0, to the nearest whole number, halves away from zero, so that
/// `round_div(-n, d) == -round_div(n, d)`.
i64 round_div(i64 n, i64 d) {
    return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

/// `n / d` rounded down, for any non-zero `d`.
i64 floor_div(i64 n, i64 d) {
    if (d < 0) {
        n = -n;
        d = -d;
    }
    return n >= 0 ? n / d : -((-n + d - 1) / d);
}

i64 sign_of(i64 v) {
    return v > 0 ? 1 : (v < 0 ? -1 : 0);
}

i64 abs64(i64 v) {
    return v < 0 ? -v : v;
}

/// Column `i` of an attitude: the body's i-th axis in world axes (Q30).
vec64 column(const mat& m, int i) {
    return {m[static_cast<std::size_t>(i)], m[static_cast<std::size_t>(3 + i)],
            m[static_cast<std::size_t>(6 + i)]};
}

/// The dot product of two Q30 vectors, as a Q30 number.
i64 dot30(const vec64& a, const vec64& b) {
    return mul30(a.x, b.x) + mul30(a.y, b.y) + mul30(a.z, b.z);
}

/// The cross product of two vectors (the result carries the units of the two multiplied).
vec64 cross(const vec64& a, const vec64& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

vec64 widen(const vec& v) {
    return {v.x, v.y, v.z};
}

/// A vector of 64-bit numbers cut down to 32-bit ones (callers keep to ranges where nothing is
/// cut).
vec narrow(const vec64& v) {
    constexpr i64 most = std::numeric_limits<std::int32_t>::max();
    return {static_cast<std::int32_t>(clamp64(v.x, -most, most)),
            static_cast<std::int32_t>(clamp64(v.y, -most, most)),
            static_cast<std::int32_t>(clamp64(v.z, -most, most))};
}

/// `v` times the Q30 unit vector `n`, each component rounded: the vector of length `v` along `n`.
vec64 along(const vec& n, i64 v) {
    return {mul30(v, n.x), mul30(v, n.y), mul30(v, n.z)};
}

/// A velocity held to 2^24 on each axis, so that the products of the bump stay in range.
vec64 held(const vec& v) {
    constexpr i64 most = i64{1} << 24;
    return {clamp64(v.x, -most, most), clamp64(v.y, -most, most), clamp64(v.z, -most, most)};
}

/// The world position of the box's middle.
vec64 world_centre(const box_local& b, const pose& p) {
    const vec64 off = rotate(p.facing, widen(b.centre));
    return {p.at.x + off.x, p.at.y + off.y, p.at.z + off.z};
}

/// The point of the box (a box of `half` extents about `centre` in the body's frame) that lies
/// furthest along `direction` (a Q30 vector of the world), in the world. An axis the direction runs
/// nearly square to gives the middle of that side.
vec64 support(const box_local& b, const pose& p, const vec& direction, int toward) {
    const vec64 local = unrotate(p.facing, widen(direction));
    constexpr i64 square = i64{1} << 22;
    const auto pick = [&](i64 comp, i64 half) {
        return abs64(comp) < square ? i64{0} : toward * sign_of(comp) * half;
    };
    const vec64 off = rotate(
        p.facing, {pick(local.x, b.half.x), pick(local.y, b.half.y), pick(local.z, b.half.z)});
    const vec64 c = world_centre(b, p);
    return {c.x + off.x, c.y + off.y, c.z + off.z};
}

/// Whether the bounding spheres of the two shapes, each widened by half of `margin`, are apart,
/// by squared distance in whole numbers (a distance past the reach on any axis is apart already,
/// so no square overflows). A `margin` is held within 0 to 2^28.
bool spheres_apart(const shape& a, const pose& pa, const shape& b, const pose& pb, i64 margin) {
    const i64 reach = std::min<i64>(std::max<i64>(a.bound, 0) + std::max<i64>(b.bound, 0) +
                                        clamp64(margin, 0, i64{1} << 28),
                                    i64{1} << 30);
    const i64 dx = static_cast<i64>(pa.at.x) - pb.at.x, dy = static_cast<i64>(pa.at.y) - pb.at.y,
              dz = static_cast<i64>(pa.at.z) - pb.at.z;
    if (abs64(dx) > reach || abs64(dy) > reach || abs64(dz) > reach)
        return true;
    return dx * dx + dy * dy + dz * dz > reach * reach;
}

/// Where the contact of a face hit is: the box `ref` (at `pr`) owns the face axis `ka` (0 to 2) the
/// normal `n` runs along, and `inc` (at `pi`) is the other box. `deep_ref` and `deep_inc` are the
/// two boxes' deepest points into each other. Along the two sides of the face the point is held
/// within the stretch where the boxes' extents overlap: a face lying flat on the other (no corner
/// of `inc` is the deepest) takes the middle of that stretch and the middle of the two deepest
/// planes along the normal, so that swapping the two boxes gives the same point; a corner or an
/// edge keeps its place, held within the stretch. The sums are about the reference box's middle, so
/// that the Q30 rounding stays under a unit.
vec64 face_point(const box_local& ref, const pose& pr, int ka, const box_local& inc, const pose& pi,
                 const vec& n, const vec64& deep_ref, const vec64& deep_inc, const vec64& deep_pt) {
    const vec64 o = world_centre(ref, pr);
    const vec64 ci = world_centre(inc, pi);
    const vec64 off_i{ci.x - o.x, ci.y - o.y, ci.z - o.z};
    const std::array<i64, 3> href{ref.half.x, ref.half.y, ref.half.z};
    const std::array<i64, 3> hinc{inc.half.x, inc.half.y, inc.half.z};
    const vec64 local = unrotate(pi.facing, widen(n));
    constexpr i64 square = i64{1} << 22;
    const int slanted =
        (abs64(local.x) >= square) + (abs64(local.y) >= square) + (abs64(local.z) >= square);
    const bool flat = slanted == 1;

    const vec64 e_n = column(pr.facing, ka);
    std::array<i64, 3> coord{}; // the point along the reference box's three axes
    const vec64 rel{deep_pt.x - o.x, deep_pt.y - o.y, deep_pt.z - o.z};
    for (int k = 0; k < 3; ++k) {
        const vec64 e = column(pr.facing, k);
        i64 c = dot30(rel, e);
        if (k != ka) {
            // The incident box's reach along this axis: its middle and the sum of its half sides.
            const i64 mid = dot30(off_i, e);
            i64 reach = 0;
            for (int m = 0; m < 3; ++m)
                reach +=
                    mul30(hinc[static_cast<std::size_t>(m)], abs64(dot30(e, column(pi.facing, m))));
            const i64 lo = std::max(-href[static_cast<std::size_t>(k)], mid - reach);
            const i64 hi = std::min(href[static_cast<std::size_t>(k)], mid + reach);
            c = flat ? round_div(lo + hi, 2) : clamp64(c, std::min(lo, hi), std::max(lo, hi));
        } else if (flat) {
            // The middle of the two deepest planes, along the normal `n`.
            const vec64 a1{deep_ref.x - o.x, deep_ref.y - o.y, deep_ref.z - o.z};
            const vec64 a2{deep_inc.x - o.x, deep_inc.y - o.y, deep_inc.z - o.z};
            const i64 along_n = round_div(dot30(a1, widen(n)) + dot30(a2, widen(n)), 2);
            c = dot30(widen(n), e_n) >= 0 ? along_n : -along_n;
        }
        coord[static_cast<std::size_t>(k)] = c;
    }
    vec64 point = o;
    for (int k = 0; k < 3; ++k) {
        const vec64 e = column(pr.facing, k);
        const i64 c = coord[static_cast<std::size_t>(k)];
        point.x += mul30(c, e.x), point.y += mul30(c, e.y), point.z += mul30(c, e.z);
    }
    return point;
}

} // namespace

/// Widens the flat world's boxes to fine units and works out the numbers of the whole shape.
shape shape_of(std::span<const hit_box> boxes, std::int32_t radius) {
    shape s;
    if (boxes.empty()) {
        const std::int32_t h = std::max<std::int32_t>(radius, 1) * 256;
        s.boxes.push_back({{0, 0, 0}, {h, h, h}});
    } else {
        for (const auto& b : boxes) {
            // The middle is the corner plus half the size: 128 fine units to each half unit.
            s.boxes.push_back(
                {{(2 * b.x + b.dx) * 128, (2 * b.y + b.dy) * 128, (2 * b.z + b.dz) * 128},
                 {b.dx * 128, b.dy * 128, b.dz * 128}});
        }
    }
    i64 thin = std::numeric_limits<i64>::max();
    for (const auto& b : s.boxes) {
        s.bound = std::max(s.bound, length(widen(b.centre)) + length(widen(b.half)));
        thin = std::min({thin, i64{2} * b.half.x, i64{2} * b.half.y, i64{2} * b.half.z});
    }
    // (A box of no thickness would have a frame cut into as many parts as the pack allows, and
    // every pair near it swept at every place: a side counts for at least one unit.)
    s.thin = std::max<i64>(thin, 256);

    // Radius of gyration of the boxes as solid and equally dense: weights are the volumes (cut down
    // to 16 bits), the sums are in half units so that they stay whole and in 64 bits.
    std::array<i64, 64> weight{};
    i64 widest = 0;
    const std::size_t count = std::min<std::size_t>(s.boxes.size(), weight.size());
    for (std::size_t i = 0; i < count; ++i) {
        const auto& h = s.boxes[i].half;
        weight[i] = abs64(h.x / 64) * abs64(h.y / 64) * abs64(h.z / 64);
        widest = std::max(widest, weight[i]);
    }
    int shift = 0;
    while ((widest >> shift) >= (i64{1} << 16))
        ++shift;
    i64 total = 0, moment = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& b = s.boxes[i];
        const i64 w = widest == 0 ? 1 : weight[i] >> shift;
        const i64 cx = b.centre.x / 128, cy = b.centre.y / 128, cz = b.centre.z / 128;
        const i64 sx = b.half.x / 64, sy = b.half.y / 64, sz = b.half.z / 64;
        total += w;
        moment += w * (cx * cx + cy * cy + cz * cz + (sx * sx + sy * sy + sz * sz) / 12);
    }
    // (A box of no size, or a list of nothing but such boxes, still gives a radius of 1.)
    const i64 mean = total > 0 ? std::max<i64>(moment, 0) / total : 0;
    s.gyration =
        std::max<i64>(1, static_cast<i64>(isqrt64(static_cast<std::uint64_t>(mean * 32768 / 3))));
    return s;
}

/// The fifteen-axis test of two oriented boxes, in whole numbers.
overlap sat(const box_local& a, const pose& pa, const box_local& b, const pose& pb) {
    overlap out;
    const std::array<i64, 3> ha{a.half.x, a.half.y, a.half.z};
    const std::array<i64, 3> hb{b.half.x, b.half.y, b.half.z};
    const vec64 ca = world_centre(a, pa), cb = world_centre(b, pb);
    const vec64 t{cb.x - ca.x, cb.y - ca.y, cb.z - ca.z};
    const vec64 ta = unrotate(pa.facing, t), tb = unrotate(pb.facing, t);
    const std::array<i64, 3> ta_axis{ta.x, ta.y, ta.z};
    const std::array<i64, 3> tb_axis{tb.x, tb.y, tb.z};

    // R[i][j] is the i-th axis of `a` against the j-th of `b`; `ar` is its size plus a rounding
    // margin.
    std::array<std::array<i64, 3>, 3> r{}, ar{};
    for (int i = 0; i < 3; ++i) {
        const vec64 ai = column(pa.facing, i);
        for (int j = 0; j < 3; ++j) {
            r[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] =
                dot30(ai, column(pb.facing, j));
            ar[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] =
                abs64(r[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)]) + 1;
        }
    }
    const auto R = [&](int i, int j) {
        return r[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)];
    };
    const auto AR = [&](int i, int j) {
        return ar[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)];
    };
    const auto H = [](const std::array<i64, 3>& h, int i) {
        return h[static_cast<std::size_t>(i)];
    };

    i64 best = std::numeric_limits<i64>::max();
    int axis = -1; // 0-2 a's axes, 3-5 b's axes, 6-14 the crosses
    i64 cross_best = std::numeric_limits<i64>::max();
    int cross_axis = -1;
    constexpr i64 q = i64{1} << 30;

    for (int i = 0; i < 3; ++i) {
        const i64 ra = H(ha, i) * q;
        const i64 rb = H(hb, 0) * AR(i, 0) + H(hb, 1) * AR(i, 1) + H(hb, 2) * AR(i, 2);
        const i64 over = ra + rb - abs64(ta_axis[static_cast<std::size_t>(i)]) * q;
        if (over <= 0)
            return out;
        const i64 depth = std::max<i64>(1, (over + q / 2) / q);
        if (depth < best) {
            best = depth;
            axis = i;
        }
    }
    for (int j = 0; j < 3; ++j) {
        const i64 ra = H(ha, 0) * AR(0, j) + H(ha, 1) * AR(1, j) + H(ha, 2) * AR(2, j);
        const i64 rb = H(hb, j) * q;
        const i64 over = ra + rb - abs64(tb_axis[static_cast<std::size_t>(j)]) * q;
        if (over <= 0)
            return out;
        const i64 depth = std::max<i64>(1, (over + q / 2) / q);
        if (depth < best) {
            best = depth;
            axis = 3 + j;
        }
    }
    for (int i = 0; i < 3; ++i) {
        const int i1 = (i + 1) % 3, i2 = (i + 2) % 3;
        for (int j = 0; j < 3; ++j) {
            const int j1 = (j + 1) % 3, j2 = (j + 2) % 3;
            const i64 len = static_cast<i64>(isqrt64(
                static_cast<std::uint64_t>(std::max<i64>(0, (i64{1} << 60) - R(i, j) * R(i, j)))));
            if (len < (i64{1} << 20))
                continue; // two edges nearly parallel: the faces' axes decide
            const i64 ra = H(ha, i1) * AR(i2, j) + H(ha, i2) * AR(i1, j);
            const i64 rb = H(hb, j1) * AR(i, j2) + H(hb, j2) * AR(i, j1);
            const i64 dist = abs64(ta_axis[static_cast<std::size_t>(i2)] * R(i1, j) -
                                   ta_axis[static_cast<std::size_t>(i1)] * R(i2, j));
            const i64 over = ra + rb - dist;
            if (over <= 0)
                return out;
            const i64 depth = std::max<i64>(1, (over + len / 2) / len);
            if (depth < cross_best) {
                cross_best = depth;
                cross_axis = 6 + 3 * i + j;
            }
        }
    }
    if (cross_axis >= 0 && cross_best + 1 < best) {
        best = cross_best;
        axis = cross_axis;
    }

    // The normal along the winning axis, turned to point from b toward a (against `t`).
    vec n;
    if (axis < 3) {
        n = narrow(column(pa.facing, axis));
    } else if (axis < 6) {
        n = narrow(column(pb.facing, axis - 3));
    } else {
        const int i = (axis - 6) / 3, j = (axis - 6) % 3;
        n = unit30(cross(column(pa.facing, i), column(pb.facing, j)));
    }
    const i64 along_t = dot30(widen(n), t);
    if (along_t > 0)
        n = {-n.x, -n.y, -n.z};

    // The point: the deepest corner of the box that is pushed into the other one.
    vec64 point;
    const vec64 into_b = support(a, pa, {-n.x, -n.y, -n.z}, 1);
    const vec64 into_a = support(b, pb, n, 1);
    if (axis < 3) {
        point = face_point(a, pa, axis, b, pb, n, into_b, into_a, into_a);
    } else if (axis < 6) {
        point = face_point(b, pb, axis - 3, a, pa, n, into_a, into_b, into_b);
    } else {
        point = {round_div(into_a.x + into_b.x, 2), round_div(into_a.y + into_b.y, 2),
                 round_div(into_a.z + into_b.z, 2)};
    }
    out.hit = true;
    out.depth = best;
    out.normal = n;
    out.point = narrow(point);
    return out;
}

/// All pairs of boxes, the deepest kept.
overlap touch(const shape& a, const pose& pa, const shape& b, const pose& pb) {
    overlap best;
    if (spheres_apart(a, pa, b, pb, 0))
        return best;
    for (std::size_t i = 0; i < a.boxes.size(); ++i) {
        for (std::size_t j = 0; j < b.boxes.size(); ++j) {
            overlap o = sat(a.boxes[i], pa, b.boxes[j], pb);
            if (o.hit && (!best.hit || o.depth > best.depth)) {
                best = o;
                best.box_a = static_cast<int>(i);
                best.box_b = static_cast<int>(j);
            }
        }
    }
    return best;
}

/// The slab test in the body's own frame, with the boxes thickened by `radius`.
sweep_hit segment(const vec& from, const vec& to, std::int32_t radius, const shape& s,
                  const pose& p) {
    sweep_hit best;
    const i64 grow = std::max<std::int32_t>(radius, 0);
    const vec64 p0 =
        unrotate(p.facing, {static_cast<i64>(from.x) - p.at.x, static_cast<i64>(from.y) - p.at.y,
                            static_cast<i64>(from.z) - p.at.z});
    const vec64 p1 =
        unrotate(p.facing, {static_cast<i64>(to.x) - p.at.x, static_cast<i64>(to.y) - p.at.y,
                            static_cast<i64>(to.z) - p.at.z});
    const std::array<i64, 3> start{p0.x, p0.y, p0.z};
    const std::array<i64, 3> step{p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
    constexpr i64 whole = 65536;
    i64 best_t = std::numeric_limits<i64>::max();
    for (std::size_t k = 0; k < s.boxes.size(); ++k) {
        const auto& box = s.boxes[k];
        const std::array<i64, 3> centre{box.centre.x, box.centre.y, box.centre.z};
        const std::array<i64, 3> half{box.half.x, box.half.y, box.half.z};
        i64 enter = std::numeric_limits<i64>::min(), leave = std::numeric_limits<i64>::max();
        int enter_axis = -1, enter_side = 0;
        bool miss = false;
        for (std::size_t i = 0; i < 3 && !miss; ++i) {
            const i64 lo = centre[i] - half[i] - grow, hi = centre[i] + half[i] + grow;
            if (step[i] == 0) {
                miss = start[i] < lo || start[i] > hi;
                continue;
            }
            // Times at which the line crosses the low and high faces, in 1/65536 of the frame.
            i64 t_lo = floor_div((lo - start[i]) * whole, step[i]);
            i64 t_hi = floor_div((hi - start[i]) * whole, step[i]);
            int side = step[i] > 0 ? -1 : 1; // the low face is entered when moving up
            if (t_lo > t_hi) {
                std::swap(t_lo, t_hi);
            }
            if (t_lo > enter) {
                enter = t_lo;
                enter_axis = static_cast<int>(i);
                enter_side = side;
            }
            leave = std::min(leave, t_hi);
        }
        if (miss || enter > leave || leave < 0 || enter > whole)
            continue;
        const i64 t = std::max<i64>(enter, 0);
        if (t >= best_t)
            continue;
        best_t = t;
        best.hit = true;
        best.t = static_cast<std::uint32_t>(t);
        best.box = static_cast<int>(k);
        if (enter < 0 || enter_axis < 0) {
            // Started inside: push back against the way the segment goes.
            const vec64 back{-(static_cast<i64>(to.x) - from.x), -(static_cast<i64>(to.y) - from.y),
                             -(static_cast<i64>(to.z) - from.z)};
            best.normal = unit30(back);
            if (best.normal == vec{})
                best.normal = {0, 0, one};
        } else {
            vec64 axis_in_body{0, 0, 0};
            (enter_axis == 0   ? axis_in_body.x
             : enter_axis == 1 ? axis_in_body.y
                               : axis_in_body.z) = static_cast<i64>(enter_side) * one;
            best.normal = narrow(rotate(p.facing, axis_in_body));
        }
    }
    return best;
}

/// ceil(2 * travel / thin) held to 1..most.
int substeps(std::int64_t relative_travel, std::int64_t thin, int most) {
    if (most < 1)
        return 1;
    if (thin <= 0)
        return most;
    const i64 travel = abs64(clamp64(relative_travel, -(i64{1} << 60), i64{1} << 60));
    // (Ceiling by quotient and remainder: `thin` may be anything up to the top of 64 bits.)
    const i64 parts = 2 * travel / thin + (2 * travel % thin != 0 ? 1 : 0);
    return static_cast<int>(clamp64(parts, 1, most));
}

/// The far point's arc: bound * angle (in radians), rounded up.
std::int64_t tip_travel(angle per_frame, std::int64_t bound) {
    const i64 turned = abs64(static_cast<i64>(static_cast<std::int32_t>(per_frame)));
    const i64 reach = clamp64(bound, 0, i64{1} << 30);
    return (reach * turned + turn_units_per_radian - 1) / turn_units_per_radian;
}

/// Whether the two shapes' bounding spheres are within `margin` of touching.
bool is_near(const shape& a, const pose& pa, const shape& b, const pose& pb, std::int64_t margin) {
    return !spheres_apart(a, pa, b, pb, margin);
}

/// The impulse of a bump and what comes of it.
response resolve(const overlap& o, const motion& a, const motion& b, const contact_numbers& n) {
    response out;
    if (!o.hit)
        return out;
    const i64 ma = clamp64(a.mass, 1, 65535), mb = clamp64(b.mass, 1, 65535);
    const i64 total_mass = ma + mb;
    const vec& nv = o.normal;

    // The push: the depth and one more, shared by the masses (the lighter body goes further).
    const i64 gap = clamp64(o.depth, 0, i64{1} << 30) + 1;
    // (Each share is rounded with halves down, so that swapping the bodies swaps the shares and the
    // two together are the gap or one less.)
    const i64 push_a = (2 * gap * mb + total_mass - 1) / (2 * total_mass);
    const i64 push_b = (2 * gap * ma + total_mass - 1) / (2 * total_mass);
    out.push_a = narrow(along(nv, push_a));
    out.push_b = narrow(along(nv, -push_b));

    // The two velocities and how they close.
    const vec64 va = held(a.velocity), vb = held(b.velocity);
    const vec64 rel{va.x - vb.x, va.y - vb.y, va.z - vb.z};
    const i64 vn = dot30(rel, widen(nv));
    const vec64 slide{rel.x - mul30(vn, nv.x), rel.y - mul30(vn, nv.y), rel.z - mul30(vn, nv.z)};
    const i64 slide_speed = length(slide);
    out.scrape = slide_speed > n.scrape_speed;
    if (vn >= 0)
        return out;
    const i64 closing = -vn;
    out.closing =
        static_cast<std::int32_t>(clamp64(closing, 0, std::numeric_limits<std::int32_t>::max()));

    // The normal impulse: (1 + e) * mu * closing, with mu the reduced mass.
    const i64 e = clamp64(n.restitution, 0, 1000);
    const i64 speed_change = round_div(closing * (1000 + e), 1000);
    const i64 j_normal = round_div(speed_change * ma * mb, total_mass);
    // The sliding impulse: friction, cut off where it would stop the sliding.
    i64 j_slide = 0;
    vec slide_dir;
    if (slide_speed > 0 && n.friction > 0) {
        const i64 stop = round_div(slide_speed * ma * mb, total_mass);
        j_slide = std::min(round_div(j_normal * clamp64(n.friction, 0, 1000), 1000), stop);
        slide_dir = unit30(slide);
    }
    const vec64 jn = along(nv, j_normal), js = along(slide_dir, j_slide);
    const vec64 j{jn.x - js.x, jn.y - js.y, jn.z - js.z};
    out.impulse = length(j);
    out.dv_a = narrow({round_div(j.x, ma), round_div(j.y, ma), round_div(j.z, ma)});
    out.dv_b = narrow({-round_div(j.x, mb), -round_div(j.y, mb), -round_div(j.z, mb)});

    // The spin: the impulse's moment about the contact over mass and radius of gyration squared.
    if (n.spin_cap > 0 && n.spin_scale > 0) {
        const auto kick = [&](const motion& m, const vec& dv) {
            const vec64 arm{static_cast<i64>(o.point.x) - m.where.at.x,
                            static_cast<i64>(o.point.y) - m.where.at.y,
                            static_cast<i64>(o.point.z) - m.where.at.z};
            const vec64 moment = cross(arm, widen(dv));
            const i64 k = clamp64(m.gyration, 1, i64{1} << 26);
            // The turn is c * scale * units / (1000 * k * k). The product goes first so that a
            // small kick is not rounded away: c = q * k + r, and q (held to 2^32, a size that
            // is past any cap) and r times the factor fit in 64 bits.
            const i64 factor =
                round_div(clamp64(n.spin_scale, 0, 1000) * turn_units_per_radian, 1000);
            const auto turn = [&](i64 c) {
                const i64 q = clamp64(c / k, -(i64{1} << 32), i64{1} << 32), r = c % k;
                return round_div(q * factor + round_div(r * factor, k), k);
            };
            const vec64 world{turn(moment.x), turn(moment.y), turn(moment.z)};
            const vec64 body = unrotate(m.where.facing, world);
            const i64 cap = n.spin_cap;
            // Yaw to the right turns the other way about the up axis.
            return vec{static_cast<std::int32_t>(clamp64(body.x, -cap, cap)),
                       static_cast<std::int32_t>(clamp64(body.y, -cap, cap)),
                       static_cast<std::int32_t>(clamp64(-body.z, -cap, cap))};
        };
        out.dspin_a = kick(a, out.dv_a);
        out.dspin_b = kick(b, out.dv_b);
    }
    return out;
}

/// Reference damage scaled by the square of the speed and the reduced mass.
int ram_damage(std::int32_t closing_speed, std::int32_t mass_a, std::int32_t mass_b,
               const contact_numbers& n) {
    if (closing_speed < n.damage_floor_speed || closing_speed <= 0 || n.damage_cap <= 0)
        return 0;
    const i64 ma = clamp64(mass_a, 1, 65535), mb = clamp64(mass_b, 1, 65535);
    const i64 reduced = round_div(ma * mb, ma + mb);
    const i64 ratio = std::min<i64>(
        i64{closing_speed} * 1024 / std::max<i64>(n.damage_ref_speed, 1), i64{1} << 15);
    const i64 ref = clamp64(n.damage_ref, 0, i64{1} << 15);
    const i64 den = (i64{1} << 20) * std::max<i64>(n.damage_ref_mass, 1);
    const i64 points = round_div(ref * ratio * ratio * reduced, den);
    return static_cast<int>(clamp64(points, 0, n.damage_cap));
}

} // namespace starspeed::games::combat::wide
