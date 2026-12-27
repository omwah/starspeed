#include "games/wide/combat/manifold.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace starspeed::games::combat::wide {

namespace {

using i64 = std::int64_t;

/// The most corners the clipping of one face makes (a square cut by four planes: 4 + 4).
constexpr std::size_t polygon_most = 8;
/// The most candidate points taken from all the pairs of boxes of two bodies.
constexpr std::size_t candidates_most = 128;

i64 abs64(i64 v) {
    return v < 0 ? -v : v;
}

/// `n / d` for `d` above 0 to the nearest, halves away from zero.
i64 round_div(i64 n, i64 d) {
    return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

vec64 widen(const vec& v) {
    return {v.x, v.y, v.z};
}

/// Column `i` of an attitude: the body's i-th axis in world axes (Q30).
vec64 column(const mat& m, int i) {
    return {m[static_cast<std::size_t>(i)], m[static_cast<std::size_t>(3 + i)],
            m[static_cast<std::size_t>(6 + i)]};
}

/// The dot product of two Q30 vectors, as a Q30 number (the second may be any vector: the result
/// has its units).
i64 dot30(const vec64& a, const vec64& b) {
    return mul30(a.x, b.x) + mul30(a.y, b.y) + mul30(a.z, b.z);
}

vec64 minus(const vec64& a, const vec64& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

vec64 scaled30(const vec64& v, i64 by) {
    return {mul30(by, v.x), mul30(by, v.y), mul30(by, v.z)};
}

/// The world position of the box's middle.
vec64 world_centre(const box_local& b, const pose& p) {
    const vec64 off = rotate(p.facing, widen(b.centre));
    return {p.at.x + off.x, p.at.y + off.y, p.at.z + off.z};
}

/// The half extent of a box along its i-th axis.
i64 half_of(const box_local& b, int i) {
    return i == 0 ? b.half.x : (i == 1 ? b.half.y : b.half.z);
}

/// A polygon of the incident face: at most `polygon_most` corners.
struct polygon {
    std::array<vec64, polygon_most> at;
    std::size_t count = 0;
    void push(const vec64& v) {
        if (count < at.size())
            at[count++] = v;
    }
};

/// `in` clipped to the half space `sign * dot(v - centre, axis) <= limit` (Sutherland-Hodgman).
polygon clipped(const polygon& in, const vec64& centre, const vec64& axis, i64 sign, i64 limit) {
    const auto excess = [&](const vec64& v) {
        return sign * dot30(minus(v, centre), axis) - limit;
    };
    polygon out;
    for (std::size_t i = 0; i < in.count; ++i) {
        const vec64& p = in.at[i];
        const vec64& q = in.at[(i + 1) % in.count];
        const i64 dp = excess(p), dq = excess(q);
        if (dp <= 0)
            out.push(p);
        if ((dp < 0 && dq > 0) || (dp > 0 && dq < 0)) {
            // Where the edge crosses the plane: p + (q - p) * dp / (dp - dq).
            const i64 span = dp - dq;
            out.push({p.x + round_div((q.x - p.x) * dp, span),
                      p.y + round_div((q.y - p.y) * dp, span),
                      p.z + round_div((q.z - p.z) * dp, span)});
        }
    }
    return out;
}

/// The candidate points of one pair of overlapping boxes `o` (box `a` of body `a`, box `b` of
/// body `b`), added to `into`.
void add_pair(const box_local& ba, const pose& pa, const box_local& bb, const pose& pb,
              const overlap& o, std::array<vec64, candidates_most>& into, std::size_t& count) {
    if (ba.turned || bb.turned) {
        // (A turned box is an unturned one about its own middle.)
        const placed_box x = placed(ba, pa), y = placed(bb, pb);
        add_pair(x.box, x.at, y.box, y.at, o, into, count);
        return;
    }
    const auto take = [&](const vec64& v) {
        if (count < into.size())
            into[count++] = v;
    };
    const vec64 n = widen(o.normal);
    // Which box has a face along the normal (and which of its three axes).
    const auto face_along = [&](const pose& p, int& axis) {
        i64 best = -1;
        for (int k = 0; k < 3; ++k) {
            const i64 d = abs64(dot30(column(p.facing, k), n));
            if (d > best)
                best = d, axis = k;
        }
        return best;
    };
    int ka_a = 0, ka_b = 0;
    const i64 along_a = face_along(pa, ka_a), along_b = face_along(pb, ka_b);
    // About 11 degrees: the cosine is 0.98.
    constexpr i64 flat = 1052266987;
    if (std::max(along_a, along_b) < flat) {
        take(widen(o.point)); // edge to edge: the one point
        return;
    }
    // The reference box is the one whose face lies along the normal best (`a` where they tie).
    const bool ref_is_a = along_a >= along_b;
    const box_local& ref = ref_is_a ? ba : bb;
    const box_local& inc = ref_is_a ? bb : ba;
    const pose& pr = ref_is_a ? pa : pb;
    const pose& pi = ref_is_a ? pb : pa;
    const int ka = ref_is_a ? ka_a : ka_b;
    // The normal points from `b` to `a`: from the reference box toward the other is against it
    // when the reference box is `a`.
    const vec64 toward = ref_is_a ? vec64{-n.x, -n.y, -n.z} : n;
    vec64 f = column(pr.facing, ka);
    if (dot30(f, toward) < 0)
        f = {-f.x, -f.y, -f.z};
    const vec64 cr = world_centre(ref, pr), ci = world_centre(inc, pi);

    // The incident face: the face of the other box that looks most squarely against `f`.
    int kb = 0;
    i64 against = -1;
    for (int k = 0; k < 3; ++k) {
        const i64 d = abs64(dot30(column(pi.facing, k), f));
        if (d > against)
            against = d, kb = k;
    }
    vec64 g = column(pi.facing, kb);
    if (dot30(g, f) > 0)
        g = {-g.x, -g.y, -g.z};
    const int k1 = (kb + 1) % 3, k2 = (kb + 2) % 3;
    const vec64 e1 = column(pi.facing, k1), e2 = column(pi.facing, k2);
    const i64 h1 = half_of(inc, k1), h2 = half_of(inc, k2);
    const vec64 mid = [&] {
        const vec64 up = scaled30(g, half_of(inc, kb));
        return vec64{ci.x + up.x, ci.y + up.y, ci.z + up.z};
    }();
    const auto corner = [&](i64 s1, i64 s2) {
        const vec64 a1 = scaled30(e1, s1 * h1), a2 = scaled30(e2, s2 * h2);
        return vec64{mid.x + a1.x + a2.x, mid.y + a1.y + a2.y, mid.z + a1.z + a2.z};
    };
    polygon poly;
    poly.push(corner(1, 1));
    poly.push(corner(-1, 1));
    poly.push(corner(-1, -1));
    poly.push(corner(1, -1));

    // Clipped to the four side planes of the reference box.
    for (int k = 0; k < 3; ++k) {
        if (k == ka)
            continue;
        const vec64 axis = column(pr.facing, k);
        const i64 limit = half_of(ref, k);
        poly = clipped(poly, cr, axis, 1, limit);
        poly = clipped(poly, cr, axis, -1, limit);
    }
    // Kept where the corner is inside the reference box's face or no further out than the margin;
    // the point is halfway between the corner and the face.
    const i64 margin = 4 + o.depth / 4;
    const i64 face = half_of(ref, ka);
    for (std::size_t i = 0; i < poly.count; ++i) {
        const vec64& v = poly.at[i];
        const i64 d = dot30(minus(v, cr), f) - face;
        if (d > margin)
            continue;
        const vec64 shift = scaled30(f, d);
        take({v.x - round_div(shift.x, 2), v.y - round_div(shift.y, 2),
              v.z - round_div(shift.z, 2)});
    }
}

} // namespace

manifold contact_manifold(const shape& a, const pose& pa, const shape& b, const pose& pb,
                          const overlap& deepest, int most) {
    manifold m;
    m.points[0] = deepest.point;
    m.count = 1;
    most = std::clamp(most, 1, manifold_most);
    if (most < 2 || !deepest.hit)
        return m;

    std::array<vec64, candidates_most> candidates;
    std::size_t count = 0;
    // About 25 degrees: the cosine is 0.9.
    constexpr i64 same_way = 966367642;
    for (const auto& box_a : a.boxes)
        for (const auto& box_b : b.boxes) {
            const overlap o = sat(box_a, pa, box_b, pb);
            if (!o.hit || dot30(widen(o.normal), widen(deepest.normal)) < same_way)
                continue;
            add_pair(box_a, pa, box_b, pb, o, candidates, count);
        }

    // The farthest from those taken, again and again (the first of equal distances).
    constexpr i64 apart = 32;
    std::array<i64, candidates_most> nearest{};
    const auto distance2 = [](const vec64& p, const vec64& q) {
        const i64 dx = p.x - q.x, dy = p.y - q.y, dz = p.z - q.z;
        return dx * dx + dy * dy + dz * dz;
    };
    for (std::size_t i = 0; i < count; ++i)
        nearest[i] = distance2(candidates[i], widen(deepest.point));
    while (m.count < most) {
        std::size_t pick = count;
        i64 far = apart * apart - 1;
        for (std::size_t i = 0; i < count; ++i)
            if (nearest[i] > far)
                far = nearest[i], pick = i;
        if (pick == count)
            break;
        const vec64& c = candidates[pick];
        m.points[static_cast<std::size_t>(m.count++)] = {static_cast<std::int32_t>(c.x),
                                                         static_cast<std::int32_t>(c.y),
                                                         static_cast<std::int32_t>(c.z)};
        for (std::size_t i = 0; i < count; ++i)
            nearest[i] = std::min(nearest[i], distance2(candidates[i], c));
    }
    return m;
}

namespace {

struct plane_point {
    i64 u = 0, v = 0;
};

i64 cross2(const plane_point& o, const plane_point& a, const plane_point& b) {
    return (a.u - o.u) * (b.v - o.v) - (a.v - o.v) * (b.u - o.u);
}

} // namespace

vec patch_point(const manifold& m, const vec& normal, const vec& target) {
    const vec64 base = widen(m.points[0]);
    if (m.count < 2)
        return m.points[0];
    // A basis of the plane across the normal: the cross of the normal with the world axis it
    // lies least along.
    const vec64 n = widen(normal);
    const i64 ax = abs64(n.x), ay = abs64(n.y), az = abs64(n.z);
    const vec64 pick =
        ax <= ay && ax <= az ? vec64{one, 0, 0} : (ay <= az ? vec64{0, one, 0} : vec64{0, 0, one});
    const vec64 crossed{n.y * pick.z - n.z * pick.y, n.z * pick.x - n.x * pick.z,
                        n.x * pick.y - n.y * pick.x};
    const vec u =
        unit30({round_div(crossed.x, one), round_div(crossed.y, one), round_div(crossed.z, one)});
    const vec64 uw = widen(u);
    const vec v =
        unit30({round_div(n.y * uw.z - n.z * uw.y, one), round_div(n.z * uw.x - n.x * uw.z, one),
                round_div(n.x * uw.y - n.y * uw.x, one)});
    const vec64 vw = widen(v);
    const auto flat = [&](const vec64& p) {
        const vec64 d = minus(p, base);
        return plane_point{dot30(d, uw), dot30(d, vw)};
    };
    std::array<plane_point, manifold_most> pts{};
    const std::size_t count = std::min(static_cast<std::size_t>(m.count), pts.size());
    // Sorted by u, then v, each put in its place as it comes: there are no more than eight, and
    // std::sort here draws a false warning of reading past the array from an optimized GCC build.
    for (std::size_t i = 0; i < count; ++i) {
        const plane_point p = flat(widen(m.points[i]));
        std::size_t at = i;
        for (; at > 0 && (p.u != pts[at - 1].u ? p.u < pts[at - 1].u : p.v < pts[at - 1].v); --at)
            pts[at] = pts[at - 1];
        pts[at] = p;
    }
    // The convex hull, counter-clockwise (monotone chain).
    std::array<plane_point, 2 * manifold_most> hull{};
    std::size_t h = 0;
    for (std::size_t i = 0; i < count; ++i) {
        while (h >= 2 && cross2(hull[h - 2], hull[h - 1], pts[i]) <= 0)
            --h;
        hull[h++] = pts[i];
    }
    for (std::size_t i = count - 1, low = h + 1; i-- > 0;) {
        while (h >= low && cross2(hull[h - 2], hull[h - 1], pts[i]) <= 0)
            --h;
        hull[h++] = pts[i];
    }
    if (h > 1)
        --h; // (the first point comes round again at the end)
    const plane_point t = flat(widen(target));
    plane_point best = t;
    bool inside = h >= 3;
    for (std::size_t i = 0; inside && i < h; ++i)
        inside = cross2(hull[i], hull[(i + 1) % h], t) >= 0;
    if (!inside) {
        i64 nearest = INT64_MAX;
        for (std::size_t i = 0; i < h; ++i) {
            const plane_point& a = hull[i];
            const plane_point& b = hull[(i + 1) % h];
            const i64 du = b.u - a.u, dv = b.v - a.v;
            const i64 den = du * du + dv * dv;
            i64 q = 0;
            if (den > 0)
                q = std::clamp<i64>(
                    ((t.u - a.u) * du + (t.v - a.v) * dv) / std::max<i64>(1, den >> 16), 0, 65536);
            const plane_point c{a.u + round_div(du * q, 65536), a.v + round_div(dv * q, 65536)};
            const i64 d = (c.u - t.u) * (c.u - t.u) + (c.v - t.v) * (c.v - t.v);
            if (d < nearest)
                nearest = d, best = c;
        }
    }
    const vec64 lifted{base.x + mul30(best.u, uw.x) + mul30(best.v, vw.x),
                       base.y + mul30(best.u, uw.y) + mul30(best.v, vw.y),
                       base.z + mul30(best.u, uw.z) + mul30(best.v, vw.z)};
    return {static_cast<std::int32_t>(lifted.x), static_cast<std::int32_t>(lifted.y),
            static_cast<std::int32_t>(lifted.z)};
}

} // namespace starspeed::games::combat::wide
