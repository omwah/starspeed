#include "games/common/combat/wide/contact.h"

#include <algorithm>
#include <array>
#include <bit>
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

/// An unsigned number of 128 bits, for the products and quotients of the rigid bump that do not fit
/// in 64 bits (the portable way: no compiler extension).
struct u128 {
    std::uint64_t hi = 0, lo = 0;
};

/// The magnitude of a signed number (exact for every value, the lowest included).
std::uint64_t magnitude64(i64 v) {
    return v < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
}

/// `a * b` in 128 bits, from 32-bit limbs.
u128 mul_wide(std::uint64_t a, std::uint64_t b) {
    constexpr std::uint64_t low = 0xFFFFFFFFull;
    const std::uint64_t a0 = a & low, a1 = a >> 32, b0 = b & low, b1 = b >> 32;
    const std::uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    const std::uint64_t mid = (p00 >> 32) + (p01 & low) + (p10 & low);
    return {p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32), (p00 & low) | (mid << 32)};
}

/// `a + b` (callers keep the sum below 2^128).
u128 plus128(const u128& a, const u128& b) {
    u128 r{a.hi + b.hi, a.lo + b.lo};
    if (r.lo < a.lo)
        ++r.hi;
    return r;
}

/// `a - b` for `a` not below `b`.
u128 minus128(const u128& a, const u128& b) {
    u128 r{a.hi - b.hi, a.lo - b.lo};
    if (a.lo < b.lo)
        --r.hi;
    return r;
}

/// Whether `a` is below `b`.
bool below128(const u128& a, const u128& b) {
    return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo);
}

/// `a * b` for a product that stays below 2^128.
u128 times128(const u128& a, std::uint64_t b) {
    u128 r = mul_wide(a.lo, b);
    r.hi += a.hi * b;
    return r;
}

/// `n / d` and its remainder, for `d` from 1 to 2^63 - 1: the schoolbook method, a bit at a time
/// (the remainder is below `d` before each shift, so that it never overflows).
u128 divide128(const u128& n, std::uint64_t d, std::uint64_t& rem) {
    u128 q;
    std::uint64_t r = 0;
    for (int i = 127; i >= 0; --i) {
        const std::uint64_t bit = i >= 64 ? (n.hi >> (i - 64)) & 1 : (n.lo >> i) & 1;
        r = (r << 1) | bit;
        if (r >= d) {
            r -= d;
            (i >= 64 ? q.hi : q.lo) |= std::uint64_t{1} << (i & 63);
        }
    }
    rem = r;
    return q;
}

/// A 128-bit quotient as a signed 64-bit number with the sign `negative`, cut to +-INT64_MAX.
i64 signed_of(const u128& q, bool negative) {
    constexpr auto most = static_cast<std::uint64_t>(std::numeric_limits<i64>::max());
    const i64 cut = static_cast<i64>(q.hi != 0 ? most : std::min(q.lo, most));
    return negative ? -cut : cut;
}

/// `a * b / c` to the nearest whole number, halves away from zero, with the product in 128 bits
/// (`c` from 1 up; a result past 63 bits is cut to +-INT64_MAX).
i64 mul_div(i64 a, i64 b, i64 c) {
    std::uint64_t rem = 0;
    u128 q =
        divide128(mul_wide(magnitude64(a), magnitude64(b)), static_cast<std::uint64_t>(c), rem);
    if (rem >= static_cast<std::uint64_t>(c) - rem)
        q = plus128(q, {0, 1});
    return signed_of(q, (a < 0) != (b < 0));
}

/// `x * y / k` to the nearest whole number (halves up) for a divisor `k` of up to 127 bits and
/// non-negative `x`, `y` (the remainder is below `k` before each shift, so it never overflows); a
/// result past 63 bits is cut to INT64_MAX.
i64 mul_div_wide(i64 x, i64 y, const u128& k) {
    const u128 n = mul_wide(static_cast<std::uint64_t>(x), static_cast<std::uint64_t>(y));
    u128 q, r;
    for (int i = 127; i >= 0; --i) {
        const std::uint64_t bit = i >= 64 ? (n.hi >> (i - 64)) & 1 : (n.lo >> i) & 1;
        r = {(r.hi << 1) | (r.lo >> 63), (r.lo << 1) | bit};
        if (!below128(r, k)) {
            r = minus128(r, k);
            (i >= 64 ? q.hi : q.lo) |= std::uint64_t{1} << (i & 63);
        }
    }
    if (!below128(r, minus128(k, r)))
        q = plus128(q, {0, 1});
    return signed_of(q, false);
}

/// `n / (d1 * d2)` to the nearest whole number (halves up), for `d1` and `d2` from 1 to 2^63 - 1
/// and a quotient that is cut to 64 bits.
u128 divide_twice(const u128& n, std::uint64_t d1, std::uint64_t d2) {
    std::uint64_t r1 = 0, r2 = 0;
    u128 q = divide128(divide128(n, d1, r1), d2, r2);
    // The fraction left over is (r2 * d1 + r1) / (d1 * d2): it rounds up from one half.
    const u128 left = plus128(mul_wide(r2, d1), {0, r1});
    if (!below128(plus128(left, left), mul_wide(d1, d2)))
        q = plus128(q, {0, 1});
    return q;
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
    return shape_of(boxes, radius, shape_parts{});
}

namespace {

/// What each box of the list weighs (below 2^20 for the heaviest, as the sums of `shape_of` need):
/// the box's own mass if any box gives one, else its volume.
std::array<std::uint64_t, 64> weights_of(std::span<const hit_box> boxes) {
    std::array<std::uint64_t, 64> w{};
    const std::size_t count = std::min<std::size_t>(boxes.size(), w.size());
    bool given = false;
    for (std::size_t i = 0; i < count; ++i)
        given = given || boxes[i].mass != 0;
    if (given) {
        for (std::size_t i = 0; i < count; ++i)
            w[i] = boxes[i].mass;
        return w;
    }
    std::uint64_t biggest = 0;
    for (std::size_t i = 0; i < count; ++i) {
        w[i] = static_cast<std::uint64_t>(abs64(boxes[i].dx)) *
               static_cast<std::uint64_t>(abs64(boxes[i].dy)) *
               static_cast<std::uint64_t>(abs64(boxes[i].dz));
        biggest = std::max(biggest, w[i]);
    }
    const int down = std::max(0, std::bit_width(biggest) - 20);
    for (std::size_t i = 0; i < count; ++i)
        w[i] >>= down;
    return w;
}

} // namespace

shape shape_of(std::span<const hit_box> boxes, std::int32_t radius, const shape_parts& parts) {
    // The boxes the body has, and what each weighs (`parts`).
    std::vector<hit_box> kept;
    std::array<std::uint64_t, 64> given{};
    std::uint64_t weight_all = 0, weight_kept = 0;
    if (parts.special() && !boxes.empty()) {
        const auto all = weights_of(boxes);
        const std::size_t count = std::min<std::size_t>(boxes.size(), all.size());
        for (std::size_t i = 0; i < count; ++i)
            weight_all += all[i];
        for (std::size_t i = 0; i < count; ++i)
            if ((parts.lost >> i & 1) == 0) {
                given[kept.size()] = all[i];
                kept.push_back(boxes[i]);
            }
        if (kept.empty())
            given[0] = all[0], kept.push_back(boxes[0]);
        for (std::size_t i = 0; i < kept.size(); ++i)
            weight_kept += given[i];
        boxes = kept;
    }
    const bool weighed = parts.special() && !boxes.empty();
    shape s;
    s.weight = weight_kept, s.weight_all = weight_all;
    if (boxes.empty()) {
        const std::int32_t h = std::max<std::int32_t>(radius, 1) * 256;
        s.boxes.push_back({{0, 0, 0}, {h, h, h}});
    } else {
        for (const auto& b : boxes) {
            // The middle is the corner plus half the size: 128 fine units to each half unit.
            // (Each number is `unit` units: 1 for every body but a large one's.)
            const std::int32_t k = std::max<std::int32_t>(parts.unit, 1) * 128;
            box_local made{{(2 * b.x + b.dx) * k, (2 * b.y + b.dy) * k, (2 * b.z + b.dz) * k},
                           {b.dx * k, b.dy * k, b.dz * k}};
            if (b.yaw != 0 || b.pitch != 0 || b.roll != 0) {
                // (A 16-bit angle is the top half of a wide one.)
                const auto wide = [](std::int16_t a) {
                    return static_cast<angle>(static_cast<std::uint16_t>(a)) << 16;
                };
                made.turn = from_angles(wide(b.yaw), wide(b.pitch), wide(b.roll));
                made.turned = true;
            }
            s.boxes.push_back(made);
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
        weight[i] = weighed ? static_cast<i64>(given[i])
                            : abs64(h.x / 64) * abs64(h.y / 64) * abs64(h.z / 64);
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

    // The centre of mass and the inertia about each axis through it, for the rigid bump. Each box
    // weighs as its volume (the product of its half extents, shifted down to below 2^20 for the
    // largest; boxes of a millionth of the largest weigh nothing), so every sum below is exact in
    // 64 bits (a weight of 20 bits, a coordinate of 26, 64 boxes: 2^52) or in 128.
    std::array<u128, 64> vol{};
    u128 biggest;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& h = s.boxes[i].half;
        vol[i] = times128(mul_wide(magnitude64(h.x), magnitude64(h.y)), magnitude64(h.z));
        if (below128(biggest, vol[i]))
            biggest = vol[i];
    }
    // (Half extents are within 2^31, so a volume is within 2^93.)
    const int width =
        biggest.hi != 0 ? 128 - std::countl_zero(biggest.hi) : 64 - std::countl_zero(biggest.lo);
    const int down = std::max(0, width - 20);
    const auto lowered = [down](const u128& v) {
        if (down == 0)
            return v.lo;
        return down >= 64 ? v.hi >> (down - 64) : (v.lo >> down) | (v.hi << (64 - down));
    };
    std::array<std::uint64_t, 64> w{};
    std::uint64_t sum_w = 0;
    for (std::size_t i = 0; i < count; ++i) {
        w[i] = weighed ? given[i] : lowered(vol[i]);
        sum_w += w[i];
    }
    if (sum_w == 0) {
        // (Every box weighs nothing: they count alike.)
        for (std::size_t i = 0; i < count; ++i)
            w[i] = 1;
        sum_w = count;
    }
    if (count > 0) {
        i64 mx = 0, my = 0, mz = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const auto weight = static_cast<i64>(w[i]);
            mx += weight * s.boxes[i].centre.x;
            my += weight * s.boxes[i].centre.y;
            mz += weight * s.boxes[i].centre.z;
        }
        const auto total_w = static_cast<i64>(sum_w);
        const vec com{static_cast<std::int32_t>(round_div(mx, total_w)),
                      static_cast<std::int32_t>(round_div(my, total_w)),
                      static_cast<std::int32_t>(round_div(mz, total_w))};
        s.centre_of_mass = com;
        // (Each distance and half extent is held to 2^27, so a square is below 2^54.)
        const auto sq = [](i64 v) {
            const std::uint64_t m = std::min<std::uint64_t>(magnitude64(v), std::uint64_t{1} << 27);
            return m * m;
        };
        std::array<u128, 3> acc{};
        for (std::size_t i = 0; i < count; ++i) {
            const auto& b = s.boxes[i];
            const std::uint64_t dx = sq(static_cast<i64>(b.centre.x) - com.x),
                                dy = sq(static_cast<i64>(b.centre.y) - com.y),
                                dz = sq(static_cast<i64>(b.centre.z) - com.z);
            std::uint64_t hx = sq(b.half.x), hy = sq(b.half.y), hz = sq(b.half.z);
            if (b.turned) {
                // A turned box: its second moment along each body axis is the sum over its own
                // axes of (that axis's part along the body axis)^2 times half^2 (a part is a Q30
                // entry of the turn, so the squares are exact for a quarter turn and within a
                // part in 2^29 otherwise). The three products are below 2^84, worked out in 128
                // bits; each sum is at most 3 * 2^54 and fits.
                const std::array<std::uint64_t, 3> own{hx, hy, hz};
                std::array<std::uint64_t, 3> along{};
                for (std::size_t k = 0; k < 3; ++k) {
                    u128 sum;
                    for (std::size_t i = 0; i < 3; ++i) {
                        const auto part =
                            static_cast<std::uint64_t>(mul30(b.turn[k * 3 + i], b.turn[k * 3 + i]));
                        sum = plus128(sum, mul_wide(own[i], part));
                    }
                    // (Divide by 2^30, rounding down; the share of the three is 1.0 within 3.)
                    along[k] = (sum.lo >> 30) | (sum.hi << 34);
                }
                hx = along[0], hy = along[1], hz = along[2];
            }
            // The box about its own middle: (side^2 + side^2) / 12 = (half^2 + half^2) / 3.
            const std::array<std::uint64_t, 3> about{
                dy + dz + (hy + hz) / 3, dx + dz + (hx + hz) / 3, dx + dy + (hx + hy) / 3};
            for (std::size_t k = 0; k < 3; ++k)
                acc[k] = plus128(acc[k], mul_wide(about[k], w[i]));
        }
        std::array<i64, 3> k2{};
        for (std::size_t k = 0; k < 3; ++k) {
            std::uint64_t rem = 0;
            const u128 q = divide128(acc[k], sum_w, rem);
            k2[k] = std::max<i64>(1, signed_of(q, false));
        }
        s.gyration2 = {k2[0], k2[1], k2[2]};
    }
    return s;
}

placed_box placed(const box_local& box, const pose& p) {
    if (!box.turned)
        return {box, p};
    placed_box out;
    out.box.half = box.half;
    const vec64 c = world_centre(box, p);
    const auto cut = [](i64 v) {
        return static_cast<std::int32_t>(clamp64(v, std::numeric_limits<std::int32_t>::min(),
                                                 std::numeric_limits<std::int32_t>::max()));
    };
    out.at.at = {cut(c.x), cut(c.y), cut(c.z)};
    out.at.facing = multiply(p.facing, box.turn);
    return out;
}

/// The fifteen-axis test of two oriented boxes, in whole numbers.
overlap sat(const box_local& a, const pose& pa, const box_local& b, const pose& pb) {
    if (a.turned || b.turned) {
        // (A turned box is the same test on an unturned one about its own middle.)
        const placed_box x = placed(a, pa), y = placed(b, pb);
        return sat(x.box, x.at, y.box, y.at);
    }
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
    const std::array<i64, 3> body_start{p0.x, p0.y, p0.z};
    const std::array<i64, 3> body_step{p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
    constexpr i64 whole = 65536;
    i64 best_t = std::numeric_limits<i64>::max();
    for (std::size_t k = 0; k < s.boxes.size(); ++k) {
        // A turned box is met in its own frame (its middle the origin, its axes the turned
        // ones); the others in the body's.
        const bool turned = s.boxes[k].turned;
        const placed_box own = placed(s.boxes[k], p);
        const box_local& box = own.box;
        const mat& facing = own.at.facing;
        std::array<i64, 3> start = body_start, step = body_step;
        if (turned) {
            const auto frame_of = [&](const vec& v) {
                return unrotate(facing, {static_cast<i64>(v.x) - own.at.at.x,
                                         static_cast<i64>(v.y) - own.at.at.y,
                                         static_cast<i64>(v.z) - own.at.at.z});
            };
            const vec64 q0 = frame_of(from), q1 = frame_of(to);
            start = {q0.x, q0.y, q0.z};
            step = {q1.x - q0.x, q1.y - q0.y, q1.z - q0.z};
        }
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
            best.normal = narrow(rotate(facing, axis_in_body));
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

namespace {

/// One body of a rigid bump, with everything the bump needs of it worked out once.
struct rigid_side {
    i64 mass = 1;
    mat facing = identity();
    vec64 velocity;     ///< of the centre of mass, world (held to 2^24 on each axis)
    vec64 spin;         ///< angular velocity in the body's axes, right-handed, in turn units
    vec64 arm;          ///< from the centre of mass to the contact point, world (within 2^28)
    vec64 arm_body;     ///< the same in the body's axes
    vec64 kinematic;    ///< velocity of the contact point from the turn asked of the body
    vec64 radius2;      ///< squared radii of gyration about the body's axes (1 to 2^54)
    bool turns = false; ///< a bump may turn it
};

/// The body made ready for a bump at `point`.
rigid_side rigid_side_of(const motion& m, const vec& point, bool turns) {
    rigid_side s;
    s.mass = clamp64(m.mass, 1, 65535);
    s.facing = m.where.facing;
    s.velocity = held(m.velocity);
    s.turns = turns;
    constexpr i64 reach = i64{1} << 28;
    const vec64 centre = rotate(s.facing, widen(m.centre_of_mass));
    s.arm = {clamp64(static_cast<i64>(point.x) - m.where.at.x - centre.x, -reach, reach),
             clamp64(static_cast<i64>(point.y) - m.where.at.y - centre.y, -reach, reach),
             clamp64(static_cast<i64>(point.z) - m.where.at.z - centre.z, -reach, reach)};
    s.arm_body = unrotate(s.facing, s.arm);
    if (m.asked.x != 0 || m.asked.y != 0 || m.asked.z != 0) {
        // The asked turn carries the contact point about the origin (or the centre of mass): its
        // velocity is the turn crossed with the arm from the pivot, below 2^60 as the spin's is.
        const vec64 from_pivot =
            m.asked_about_centre
                ? s.arm
                : vec64{s.arm.x + centre.x, s.arm.y + centre.y, s.arm.z + centre.z};
        const vec64 turn =
            cross(rotate(s.facing, vec64{m.asked.x, m.asked.y, -static_cast<i64>(m.asked.z)}),
                  from_pivot);
        s.kinematic = {round_div(turn.x, turn_units_per_radian),
                       round_div(turn.y, turn_units_per_radian),
                       round_div(turn.z, turn_units_per_radian)};
    }
    // (The spin is the flat world's: yaw to the right turns the other way about the up axis.)
    s.spin = {m.spin.x, m.spin.y, -static_cast<i64>(m.spin.z)};
    constexpr i64 most = i64{1} << 54;
    if (m.gyration2.x > 0 && m.gyration2.y > 0 && m.gyration2.z > 0) {
        s.radius2 = {clamp64(m.gyration2.x, 1, most), clamp64(m.gyration2.y, 1, most),
                     clamp64(m.gyration2.z, 1, most)};
    } else {
        const i64 k = clamp64(m.gyration, 1, i64{1} << 26);
        s.radius2 = {k * k, k * k, k * k};
    }
    return s;
}

/// The velocity of the contact point of `s` (world, fine units a frame), the body's spin being
/// `spin` (its own axes, turn units): the velocity plus the spin crossed with the arm. The cross
/// product is below 2^60 (spin below 2^31, arm below 2^28 on each axis).
vec64 point_velocity(const rigid_side& s, const vec64& spin) {
    const vec64 turn = cross(rotate(s.facing, spin), s.arm);
    return {s.velocity.x + s.kinematic.x + round_div(turn.x, turn_units_per_radian),
            s.velocity.y + s.kinematic.y + round_div(turn.y, turn_units_per_radian),
            s.velocity.z + s.kinematic.z + round_div(turn.z, turn_units_per_radian)};
}

/// 1 (as 2^24) plus how much more the contact point of `s` gives to a push along `dir` (a Q30 unit
/// vector of the world) for the turning it allows: `sum_i c_i^2 / k_i^2` for `c = arm x dir` in
/// the body's axes, in Q24, each term held to 2^60 (a contact point 2^18 times as far from the
/// axis as the radius of gyration: far past anything a shape's boxes allow, and an impulse of a
/// few units by then). Gives `c` in 1/64ths of a fine unit in `c64`,
/// for the change of spin. `c` is below 2^35 (the arm below 2^29 on each axis, a unit vector), so
/// that every product is below 2^128.
i64 give_of(const rigid_side& s, const vec& dir, vec64& c64) {
    const vec64 d = unrotate(s.facing, widen(dir));
    const vec64 c = cross(s.arm_body, d);
    c64 = {round_div(c.x, i64{1} << 24), round_div(c.y, i64{1} << 24),
           round_div(c.z, i64{1} << 24)};
    if (!s.turns)
        return i64{1} << 24;
    constexpr i64 most = i64{1} << 60;
    const auto part = [&](i64 ci, i64 k2) { return std::min(mul_div(ci, ci * 4096, k2), most); };
    return (i64{1} << 24) + part(c64.x, s.radius2.x) + part(c64.y, s.radius2.y) +
           part(c64.z, s.radius2.z);
}

/// The change of one axis of the spin (turn units) that the angular impulse `j1 * c1 - j2 * c2`
/// makes (impulses from 0 to 2^48, `c` in 1/64ths of a fine unit as `give_of` gives):
/// `units_per_radian * (j1 * c1 - j2 * c2) / (64 * mass * k^2)`, rounded, halves away from zero,
/// with every product in 128 bits (the numerator is below 2^113).
i64 spin_change(i64 j1, i64 c1, i64 j2, i64 c2, i64 mass, i64 k2) {
    const u128 p1 = mul_wide(static_cast<std::uint64_t>(j1), magnitude64(c1));
    const u128 p2 = mul_wide(static_cast<std::uint64_t>(j2), magnitude64(c2));
    const bool neg1 = c1 < 0, neg2 = !(c2 < 0); // (the second term is taken away)
    u128 sum;
    bool negative;
    if (neg1 == neg2) {
        sum = plus128(p1, p2), negative = neg1;
    } else if (below128(p1, p2)) {
        sum = minus128(p2, p1), negative = neg2;
    } else {
        sum = minus128(p1, p2), negative = neg1;
    }
    const u128 top = times128(sum, static_cast<std::uint64_t>(turn_units_per_radian));
    return signed_of(
        divide_twice(top, static_cast<std::uint64_t>(64 * mass), static_cast<std::uint64_t>(k2)),
        negative);
}

/// One answer of the rigid bump for the two bodies as they are given: the impulses and the changes
/// of spin each would make (in the body's axes, the yaw's sign as the flat world has it), not yet
/// held to a cap.
struct rigid_answer {
    i64 j_normal = 0, j_slide = 0;
    vec64 j;                ///< the whole impulse on `a` (the other body takes the opposite)
    vec64 dspin_a, dspin_b; ///< the changes of spin
};

/// The scale of `raised`: 2^40 is the body's own inertia; a smaller scale raises it in proportion
/// (to 2^40 / scale times its own).
constexpr i64 whole_scale = i64{1} << 40;

/// The body with its inertia about every axis raised to 2^40 / `scale` times its own (the scale
/// from 1 to 2^40; the squared radii are held below 2^62).
rigid_side raised(const rigid_side& s, i64 scale) {
    rigid_side r = s;
    constexpr i64 most = i64{1} << 62;
    r.radius2 = {clamp64(mul_div(s.radius2.x, whole_scale, scale), 1, most),
                 clamp64(mul_div(s.radius2.y, whole_scale, scale), 1, most),
                 clamp64(mul_div(s.radius2.z, whole_scale, scale), 1, most)};
    return r;
}

/// The most that one axis of a change of spin turns.
i64 most_axis(const vec64& d) {
    return std::max({abs64(d.x), abs64(d.y), abs64(d.z)});
}

/// The bump of two rigid bodies: see `resolve`.
void rigid_bump(response& out, const overlap& o, const motion& a, const motion& b,
                const contact_numbers& n, i64 ma, i64 mb) {
    const bool turns = n.spin_cap > 0;
    const rigid_side sa = rigid_side_of(a, o.point, turns), sb = rigid_side_of(b, o.point, turns);
    const vec& nv = o.normal;

    // How the two contact points move against each other, for the velocities and spins given.
    const auto relative = [&](const rigid_side& x, const rigid_side& y, const vec64& spin_a,
                              const vec64& spin_b, const vec64& va, const vec64& vb) {
        rigid_side p = x, q = y;
        p.velocity = va, q.velocity = vb;
        const vec64 pa = point_velocity(p, spin_a), pb = point_velocity(q, spin_b);
        return vec64{pa.x - pb.x, pa.y - pb.y, pa.z - pb.z};
    };
    const vec64 rel = relative(sa, sb, sa.spin, sb.spin, sa.velocity, sb.velocity);
    const i64 vn = dot30(rel, widen(nv));
    const vec64 slide{rel.x - mul30(vn, nv.x), rel.y - mul30(vn, nv.y), rel.z - mul30(vn, nv.z)};
    out.scrape = length(slide) > n.scrape_speed;
    if (vn >= 0)
        return;
    const i64 closing = -vn;
    out.closing =
        static_cast<std::int32_t>(clamp64(closing, 0, std::numeric_limits<std::int32_t>::max()));
    const i64 e = clamp64(n.restitution, 0, 1000);
    const i64 speed_change = round_div(closing * (1000 + e), 1000);

    // The answer for the two bodies `xa` and `xb` (the bodies as they are, or with the inertia of
    // one raised).
    const auto solve = [&](const rigid_side& xa, const rigid_side& xb) {
        rigid_answer r;
        // The normal impulse: (1 + e) * closing over K, K the sum of (1 + give) / mass of the two.
        // (K * ma * mb is in Q24, below 2^16 * 2^62 * 2: it is worked out in 128 bits.)
        vec64 cn_a, cn_b;
        const i64 give_a = give_of(xa, nv, cn_a), give_b = give_of(xb, nv, cn_b);
        r.j_normal = mul_div_wide(speed_change * (i64{1} << 24), ma * mb,
                                  plus128(mul_wide(mb, give_a), mul_wide(ma, give_b)));

        // The sliding impulse, after the normal one: the contact points' sliding then, a Coulomb
        // friction held to what would stop it (so that it never gives energy).
        vec slide_dir;
        vec64 ct_a, ct_b;
        if (n.friction > 0 && r.j_normal > 0) {
            const vec64 push = along(nv, r.j_normal);
            const auto after = [&](const rigid_side& s, const vec64& cn, i64 sign, vec64& spin) {
                spin = s.spin;
                if (s.turns) {
                    // (Held to 2^31 on each axis as a body's spin is: a small radius of gyration
                    // and a hard push turn it by far more, and the cross product that follows
                    // is below 2^60 only for a spin below 2^31.)
                    constexpr i64 most = (i64{1} << 31) - 1;
                    spin.x = clamp64(
                        spin.x + sign * spin_change(r.j_normal, cn.x, 0, 0, s.mass, s.radius2.x),
                        -most, most);
                    spin.y = clamp64(
                        spin.y + sign * spin_change(r.j_normal, cn.y, 0, 0, s.mass, s.radius2.y),
                        -most, most);
                    spin.z = clamp64(
                        spin.z + sign * spin_change(r.j_normal, cn.z, 0, 0, s.mass, s.radius2.z),
                        -most, most);
                }
                return vec64{s.velocity.x + sign * round_div(push.x, s.mass),
                             s.velocity.y + sign * round_div(push.y, s.mass),
                             s.velocity.z + sign * round_div(push.z, s.mass)};
            };
            vec64 spin_a, spin_b;
            const vec64 va = after(xa, cn_a, 1, spin_a), vb = after(xb, cn_b, -1, spin_b);
            const vec64 rel2 = relative(xa, xb, spin_a, spin_b, va, vb);
            const i64 vn2 = dot30(rel2, widen(nv));
            const vec64 slide2{rel2.x - mul30(vn2, nv.x), rel2.y - mul30(vn2, nv.y),
                               rel2.z - mul30(vn2, nv.z)};
            const i64 slide_speed = length(slide2);
            if (slide_speed > 0) {
                slide_dir = unit30(slide2);
                const u128 k_slide = plus128(mul_wide(mb, give_of(xa, slide_dir, ct_a)),
                                             mul_wide(ma, give_of(xb, slide_dir, ct_b)));
                const i64 stop = mul_div_wide(slide_speed * (i64{1} << 24), ma * mb, k_slide);
                r.j_slide =
                    std::min(round_div(r.j_normal * clamp64(n.friction, 0, 1000), 1000), stop);
            }
        }
        const vec64 jn = along(nv, r.j_normal), js = along(slide_dir, r.j_slide);
        r.j = {jn.x - js.x, jn.y - js.y, jn.z - js.z};

        // The spin: the angular impulse (arm x J) over the inertia of each axis, no scaling.
        if (turns) {
            const auto turned = [&](const rigid_side& s, const vec64& cn, const vec64& ct,
                                    i64 sign) {
                return vec64{
                    sign * spin_change(r.j_normal, cn.x, r.j_slide, ct.x, s.mass, s.radius2.x),
                    sign * spin_change(r.j_normal, cn.y, r.j_slide, ct.y, s.mass, s.radius2.y),
                    -sign * spin_change(r.j_normal, cn.z, r.j_slide, ct.z, s.mass, s.radius2.z)};
            };
            r.dspin_a = turned(xa, cn_a, ct_a, 1);
            r.dspin_b = turned(xb, cn_b, ct_b, -1);
        }
        return r;
    };

    rigid_answer r = solve(sa, sb);
    if (turns) {
        // A turn past the cap is not allowed. The bump is then solved again with the inertia of
        // the body that would turn too far raised, until its largest axis turns by the cap and
        // no more: the impulse is the one of that body, so that the contact points still part at
        // `e` times the speed they closed at, and linear momentum, and the angular momentum of the
        // body with its raised inertia, are kept, and no energy is made. (A body that turns less
        // gives the other a harder push, so the fit is repeated for both until neither is over.)
        const i64 cap = n.spin_cap;
        i64 scale_a = whole_scale, scale_b = whole_scale;
        // The largest scale up to `top` for the first (or the second) body that holds its turn to
        // the cap (to within 1/4096 of it), with the other body's inertia as it is now. The turn
        // grows with the scale, so the scale is found between one that is under the cap and one
        // that is over it, by interpolating and, when that does not halve the gap, by halving it.
        // `turn_top` is the turn at `top` if that is known (else 0).
        const auto fit = [&](bool first, i64 top, i64 turn_top) {
            const auto turn_at = [&](i64 s) {
                const rigid_answer x = first ? solve(raised(sa, s), raised(sb, scale_b))
                                             : solve(raised(sa, scale_a), raised(sb, s));
                return most_axis(first ? x.dspin_a : x.dspin_b);
            };
            i64 low = 1, high = top;
            i64 turn_low = 0, turn_high = turn_top > 0 ? turn_top : turn_at(top);
            if (turn_high <= cap)
                return top;
            bool halve = false;
            while (high - low > 1 && cap - turn_low > (cap >> 12)) {
                const i64 span = high - low;
                const i64 guess = halve ? low + span / 2
                                        : low + mul_div(span, cap - turn_low,
                                                        std::max<i64>(turn_high - turn_low, 1));
                const i64 mid = clamp64(guess, low + 1, high - 1);
                const i64 turn = turn_at(mid);
                if (turn > cap)
                    high = mid, turn_high = turn;
                else
                    low = mid, turn_low = turn;
                halve = !halve && (high - low) * 2 > span;
            }
            return low;
        };
        // (Both bodies are fitted from the same state in a round, so that the answer does not
        // depend on which body is `a`; the scales only fall in these rounds, so they settle.)
        for (int round = 0; round < 24; ++round) {
            const i64 turn_a = most_axis(r.dspin_a), turn_b = most_axis(r.dspin_b);
            if (turn_a <= cap && turn_b <= cap)
                break;
            const i64 next_a = turn_a > cap ? fit(true, scale_a, turn_a) : scale_a;
            const i64 next_b = turn_b > cap ? fit(false, scale_b, turn_b) : scale_b;
            scale_a = next_a, scale_b = next_b;
            r = solve(raised(sa, scale_a), raised(sb, scale_b));
        }
        // Friction can make a body turn less for a harder push on the other, leaving a body that
        // turns by less than the cap with its inertia raised more than it need be: such a body is
        // let back up (both together: each then turns the other less, so the cap still holds,
        // which is checked).
        for (int round = 0; round < 4; ++round) {
            const i64 turn_a = most_axis(r.dspin_a), turn_b = most_axis(r.dspin_b);
            const i64 slack = cap - (cap >> 10);
            const bool up_a = scale_a < whole_scale && turn_a < slack,
                       up_b = scale_b < whole_scale && turn_b < slack;
            if (!up_a && !up_b)
                break;
            const i64 next_a = up_a ? fit(true, whole_scale, 0) : scale_a;
            const i64 next_b = up_b ? fit(false, whole_scale, 0) : scale_b;
            const rigid_answer x = solve(raised(sa, next_a), raised(sb, next_b));
            if (most_axis(x.dspin_a) > cap || most_axis(x.dspin_b) > cap)
                break;
            scale_a = next_a, scale_b = next_b;
            r = x;
        }
    }
    out.impulse = length(r.j);
    out.normal_impulse = r.j_normal;
    out.dv_a = narrow({round_div(r.j.x, ma), round_div(r.j.y, ma), round_div(r.j.z, ma)});
    out.dv_b = narrow({-round_div(r.j.x, mb), -round_div(r.j.y, mb), -round_div(r.j.z, mb)});
    if (turns) {
        // (A turn still past the cap, which the rounds above leave only in the rarest cases, is
        // held to it.)
        const i64 cap = n.spin_cap;
        const auto held_to_cap = [&](const vec64& d) {
            return vec{static_cast<std::int32_t>(clamp64(d.x, -cap, cap)),
                       static_cast<std::int32_t>(clamp64(d.y, -cap, cap)),
                       static_cast<std::int32_t>(clamp64(d.z, -cap, cap))};
        };
        out.dspin_a = held_to_cap(r.dspin_a);
        out.dspin_b = held_to_cap(r.dspin_b);
    }
}

} // namespace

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
    if (n.rigid) {
        rigid_bump(out, o, a, b, n, ma, mb);
        return out;
    }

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
    out.normal_impulse = j_normal;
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

int ram_damage_lost(const response& r, const contact_numbers& n, int applied_restitution) {
    if (r.closing < n.damage_floor_speed || r.closing <= 0 || r.normal_impulse <= 0 ||
        n.damage_cap <= 0)
        return 0;
    const i64 e = clamp64(n.restitution, 0, 1000);
    const i64 ref = clamp64(n.damage_ref, 0, i64{1} << 15);
    const i64 ref_speed = clamp64(n.damage_ref_speed, 1, i64{1} << 24);
    const i64 ref_mass = clamp64(n.damage_ref_mass, 1, 65535);
    const i64 applied = applied_restitution < 0 ? e : clamp64(applied_restitution, 0, 1000);
    // (1 - e) * J * c / 2 over (1 - e^2) * M * v^2 / 2 is J * c / ((1 + e) * M * v^2). For a
    // centred head-on bump J is (1 + e) * mu * c, which then costs `ref` times (mu / M) *
    // (c / v)^2, as `ram_damage` does. The impulse is divided by the mass first so that no product
    // passes 2^71 (each step is in 128 bits). An impulse applied at another restitution (the
    // further points of a patch, at 0) takes out (1 - applied) * J * c / 2 against the same
    // reference.
    const i64 impulse = clamp64(r.normal_impulse, 0, i64{1} << 48);
    i64 per_mass = 0;
    if (applied == e) {
        per_mass = mul_div_wide(impulse, ref * 1000,
                                {0, static_cast<std::uint64_t>((1000 + e) * ref_mass)});
    } else if (e < 1000) {
        per_mass = mul_div_wide(impulse, ref * (1000 - applied) * 1000,
                                {0, static_cast<std::uint64_t>((1000000 - e * e) * ref_mass)});
    }
    const i64 points = mul_div_wide(clamp64(per_mass, 0, i64{1} << 40), r.closing,
                                    {0, static_cast<std::uint64_t>(ref_speed * ref_speed)});
    return static_cast<int>(clamp64(points, 0, n.damage_cap));
}

impulse_effect impulse_on(const motion& m, const vec& point, const vec64& impulse,
                          const contact_numbers& n) {
    impulse_effect out;
    const i64 mass = clamp64(m.mass, 1, 65535);
    constexpr i64 most = i64{1} << 48;
    const vec64 j{clamp64(impulse.x, -most, most), clamp64(impulse.y, -most, most),
                  clamp64(impulse.z, -most, most)};
    out.dv = narrow({round_div(j.x, mass), round_div(j.y, mass), round_div(j.z, mass)});
    if (n.spin_cap <= 0 || (j.x == 0 && j.y == 0 && j.z == 0))
        return out;
    const i64 cap = n.spin_cap;
    const auto held_to_cap = [&](const vec64& d) {
        return vec{static_cast<std::int32_t>(clamp64(d.x, -cap, cap)),
                   static_cast<std::int32_t>(clamp64(d.y, -cap, cap)),
                   static_cast<std::int32_t>(clamp64(d.z, -cap, cap))};
    };
    if (n.rigid) {
        const rigid_side s = rigid_side_of(m, point, true);
        vec64 c;
        give_of(s, unit30(j), c);
        const i64 size = length(j);
        // (The yaw's sign as a rigid bump has it: yaw to the right turns the other way.)
        out.dspin = held_to_cap({spin_change(size, c.x, 0, 0, s.mass, s.radius2.x),
                                 spin_change(size, c.y, 0, 0, s.mass, s.radius2.y),
                                 -spin_change(size, c.z, 0, 0, s.mass, s.radius2.z)});
        return out;
    }
    if (n.spin_scale <= 0)
        return out;
    // The scaled kick: the moment of the change of velocity about the body's origin over the
    // radius of gyration squared, as a bump's (see `resolve`).
    const vec64 arm{static_cast<i64>(point.x) - m.where.at.x,
                    static_cast<i64>(point.y) - m.where.at.y,
                    static_cast<i64>(point.z) - m.where.at.z};
    const vec64 moment = cross(arm, widen(out.dv));
    const i64 k = clamp64(m.gyration, 1, i64{1} << 26);
    const i64 factor = round_div(clamp64(n.spin_scale, 0, 1000) * turn_units_per_radian, 1000);
    const auto turn = [&](i64 c) {
        const i64 q = clamp64(c / k, -(i64{1} << 32), i64{1} << 32), r = c % k;
        return round_div(q * factor + round_div(r * factor, k), k);
    };
    const vec64 world{turn(moment.x), turn(moment.y), turn(moment.z)};
    const vec64 body = unrotate(m.where.facing, world);
    out.dspin = held_to_cap({body.x, body.y, -body.z});
    return out;
}

} // namespace starspeed::games::combat::wide
