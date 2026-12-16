#include "games/common/combat/combat.h"
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/wide_math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <limits>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed::games;
namespace wide = starspeed::games::combat::wide;

namespace {

using real = long double;
using i64 = std::int64_t;

/// A small fixed generator (splitmix64), so that the tests' random numbers are the same on every
/// machine.
struct rng {
    std::uint64_t state;
    explicit rng(std::uint64_t seed) : state(seed) {}
    std::uint64_t next() {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    /// A number in lo..hi.
    i64 between(i64 lo, i64 hi) {
        return lo + static_cast<i64>(next() % static_cast<std::uint64_t>(hi - lo + 1));
    }
};

/// A random attitude.
wide::mat random_facing(rng& g) {
    // (One at a time: the order in which a call's arguments are worked out is left to the
    // compiler.)
    const auto heading = static_cast<std::uint32_t>(g.next());
    const auto pitch = static_cast<std::uint32_t>(g.next());
    const auto roll = static_cast<std::uint32_t>(g.next());
    return wide::from_angles(heading, pitch, roll);
}

/// A random unit direction (Q30), from a random attitude's ahead axis.
wide::vec random_direction(rng& g) {
    const auto m = random_facing(g);
    return {m[1], m[4], m[7]};
}

wide::vec64 widen(const wide::vec& v) {
    return {v.x, v.y, v.z};
}

/// The world position of a point of the body's own frame.
wide::vec world_of(const wide::pose& p, const wide::vec64& local) {
    const auto w = wide::rotate(p.facing, local);
    return {static_cast<std::int32_t>(p.at.x + w.x), static_cast<std::int32_t>(p.at.y + w.y),
            static_cast<std::int32_t>(p.at.z + w.z)};
}

// ---- an independent, long-number reckoning of two boxes, for comparison ----

using r3 = std::array<real, 3>;

r3 axis_of(const wide::mat& m, int i) {
    constexpr real q = 1073741824.0L;
    return {m[static_cast<std::size_t>(i)] / q, m[static_cast<std::size_t>(3 + i)] / q,
            m[static_cast<std::size_t>(6 + i)] / q};
}

r3 cross_of(const r3& a, const r3& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

real dot_of(const r3& a, const r3& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/// The eight corners of the box in the world.
std::array<r3, 8> corners_of(const wide::box_local& b, const wide::pose& p) {
    std::array<r3, 8> out{};
    const std::array<r3, 3> ax{axis_of(p.facing, 0), axis_of(p.facing, 1), axis_of(p.facing, 2)};
    const wide::vec64 c = wide::rotate(p.facing, widen(b.centre));
    for (int k = 0; k < 8; ++k) {
        const real s[3] = {(k & 1) ? 1.0L : -1.0L, (k & 2) ? 1.0L : -1.0L, (k & 4) ? 1.0L : -1.0L};
        for (std::size_t d = 0; d < 3; ++d)
            out[static_cast<std::size_t>(k)][d] = static_cast<real>(d == 0   ? p.at.x + c.x
                                                                    : d == 1 ? p.at.y + c.y
                                                                             : p.at.z + c.z) +
                                                  s[0] * b.half.x * ax[0][d] +
                                                  s[1] * b.half.y * ax[1][d] +
                                                  s[2] * b.half.z * ax[2][d];
    }
    return out;
}

struct brute_result {
    real gap = -1e30L; ///< the largest separation over the axes tried (negative: overlapping)
};

/// The gap along each of the fifteen axes, from the corners' projections (the largest gap; a cross
/// axis of two nearly parallel edges is left out, as the code under test does).
brute_result brute(const wide::box_local& a, const wide::pose& pa, const wide::box_local& b,
                   const wide::pose& pb) {
    const auto ca = corners_of(a, pa), cb = corners_of(b, pb);
    std::vector<r3> axes;
    for (int i = 0; i < 3; ++i)
        axes.push_back(axis_of(pa.facing, i));
    for (int i = 0; i < 3; ++i)
        axes.push_back(axis_of(pb.facing, i));
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            auto c = cross_of(axis_of(pa.facing, i), axis_of(pb.facing, j));
            const real len = std::sqrt(dot_of(c, c));
            if (len < 2e-3L)
                continue;
            for (auto& v : c)
                v /= len;
            axes.push_back(c);
        }
    brute_result out;
    for (const auto& axis : axes) {
        real lo_a = 1e30L, hi_a = -1e30L, lo_b = 1e30L, hi_b = -1e30L;
        for (int k = 0; k < 8; ++k) {
            const real pa_ = dot_of(ca[static_cast<std::size_t>(k)], axis);
            const real pb_ = dot_of(cb[static_cast<std::size_t>(k)], axis);
            lo_a = std::min(lo_a, pa_);
            hi_a = std::max(hi_a, pa_);
            lo_b = std::min(lo_b, pb_);
            hi_b = std::max(hi_b, pb_);
        }
        out.gap = std::max(out.gap, std::max(lo_b - hi_a, lo_a - hi_b));
    }
    return out;
}

/// A random pair of boxes near enough to overlap about half the time.
struct pair_case {
    wide::box_local a, b;
    wide::pose pa, pb;
};

pair_case random_pair(rng& g) {
    pair_case c;
    c.a.half = {static_cast<std::int32_t>(g.between(300, 60000)),
                static_cast<std::int32_t>(g.between(300, 60000)),
                static_cast<std::int32_t>(g.between(300, 60000))};
    c.b.half = {static_cast<std::int32_t>(g.between(300, 60000)),
                static_cast<std::int32_t>(g.between(300, 60000)),
                static_cast<std::int32_t>(g.between(300, 60000))};
    c.a.centre = {static_cast<std::int32_t>(g.between(-5000, 5000)),
                  static_cast<std::int32_t>(g.between(-5000, 5000)),
                  static_cast<std::int32_t>(g.between(-5000, 5000))};
    c.b.centre = {static_cast<std::int32_t>(g.between(-5000, 5000)),
                  static_cast<std::int32_t>(g.between(-5000, 5000)),
                  static_cast<std::int32_t>(g.between(-5000, 5000))};
    c.pa.at = {static_cast<std::int32_t>(g.between(-1000000, 1000000)),
               static_cast<std::int32_t>(g.between(-1000000, 1000000)),
               static_cast<std::int32_t>(g.between(-1000000, 1000000))};
    const i64 reach = (std::max({c.a.half.x, c.a.half.y, c.a.half.z}) +
                       std::max({c.b.half.x, c.b.half.y, c.b.half.z})) *
                      2 / 3;
    c.pb.at = {static_cast<std::int32_t>(c.pa.at.x + g.between(-reach, reach)),
               static_cast<std::int32_t>(c.pa.at.y + g.between(-reach, reach)),
               static_cast<std::int32_t>(c.pa.at.z + g.between(-reach, reach))};
    c.pa.facing = random_facing(g);
    c.pb.facing = random_facing(g);
    if (g.between(0, 5) == 0) // some pairs with their axes square to the world's
        c.pa.facing = c.pb.facing = wide::identity();
    return c;
}

/// How much `p` lies inside the box `b` at `pb` (the least distance to a face, negative outside),
/// in fine units.
real inside_by(const r3& p, const wide::box_local& b, const wide::pose& pb) {
    const wide::vec64 c = wide::rotate(pb.facing, widen(b.centre));
    const r3 d{p[0] - (pb.at.x + c.x), p[1] - (pb.at.y + c.y), p[2] - (pb.at.z + c.z)};
    real least = 1e30L;
    const std::array<real, 3> half{static_cast<real>(b.half.x), static_cast<real>(b.half.y),
                                   static_cast<real>(b.half.z)};
    for (int i = 0; i < 3; ++i)
        least = std::min(least, half[static_cast<std::size_t>(i)] -
                                    std::abs(dot_of(d, axis_of(pb.facing, i))));
    return least;
}

} // namespace

TEST(wide_contact, the_box_test_agrees_with_a_brute_force_one_on_ten_thousand_pairs) {
    rng g(0xC0DE0001);
    int overlapping = 0, apart = 0, corner_inside = 0;
    for (int n = 0; n < 10000; ++n) {
        const auto c = random_pair(g);
        const auto o = wide::sat(c.a, c.pa, c.b, c.pb);
        const auto expected = brute(c.a, c.pa, c.b, c.pb);
        if (expected.gap >= 2) {
            ++apart;
            EXPECT_FALSE(o.hit) << "pair " << n << " gap " << static_cast<double>(expected.gap);
        } else if (expected.gap <= -1) {
            ++overlapping;
            ASSERT_TRUE(o.hit) << "pair " << n << " gap " << static_cast<double>(expected.gap);
            EXPECT_LE(std::abs(static_cast<double>(o.depth + expected.gap)), 2.0)
                << "pair " << n << " depth " << o.depth << " brute "
                << static_cast<double>(-expected.gap);
            // The normal is a unit vector pointing from b toward a.
            EXPECT_LE(std::abs(static_cast<real>(wide::length(widen(o.normal))) - 1073741824.0L),
                      8);
            const r3 toward_a{static_cast<real>(c.pa.at.x - c.pb.at.x),
                              static_cast<real>(c.pa.at.y - c.pb.at.y),
                              static_cast<real>(c.pa.at.z - c.pb.at.z)};
            const wide::vec64 ra = wide::rotate(c.pa.facing, widen(c.a.centre));
            const wide::vec64 rb = wide::rotate(c.pb.facing, widen(c.b.centre));
            const r3 centres{toward_a[0] + ra.x - rb.x, toward_a[1] + ra.y - rb.y,
                             toward_a[2] + ra.z - rb.z};
            EXPECT_GE(dot_of(centres, {static_cast<real>(o.normal.x), static_cast<real>(o.normal.y),
                                       static_cast<real>(o.normal.z)}),
                      0);
        }
        // Sampled corners: a corner of one box well inside the other means an overlap.
        for (const auto& corner : corners_of(c.a, c.pa))
            if (inside_by(corner, c.b, c.pb) >= 2) {
                ++corner_inside;
                EXPECT_TRUE(o.hit);
                break;
            }
        for (const auto& corner : corners_of(c.b, c.pb))
            if (inside_by(corner, c.a, c.pa) >= 2) {
                EXPECT_TRUE(o.hit);
                break;
            }
    }
    RecordProperty("overlapping", overlapping);
    RecordProperty("apart", apart);
    EXPECT_GT(overlapping, 2500);
    EXPECT_GT(apart, 1500);
    EXPECT_GT(corner_inside, 500);
}

TEST(wide_contact,
     a_hit_names_a_point_on_the_contact_and_boxes_squared_to_the_world_give_the_face) {
    // Two cubes of half side 1000, the second 1500 along +y of the first: 500 deep, along y.
    const wide::box_local box{{0, 0, 0}, {1000, 1000, 1000}};
    wide::pose a, b;
    b.at = {0, 1500, 0};
    const auto o = wide::sat(box, a, box, b);
    ASSERT_TRUE(o.hit);
    EXPECT_EQ(o.depth, 500);
    EXPECT_EQ(o.normal, (wide::vec{0, -wide::one, 0})); // from b toward a
    // The corner of b's face that a's face reaches, or the middle of the face: on the y between.
    EXPECT_GE(o.point.y, 500);
    EXPECT_LE(o.point.y, 1000);
    // Swapped, the normal turns about.
    const auto back = wide::sat(box, b, box, a);
    ASSERT_TRUE(back.hit);
    EXPECT_EQ(back.normal, (wide::vec{0, wide::one, 0}));
    EXPECT_EQ(back.depth, 500);
    // Apart by a single unit: no hit; touching to within the margin: a hit of depth 1.
    b.at = {0, 2001, 0};
    EXPECT_FALSE(wide::sat(box, a, box, b).hit);
    b.at = {0, 1999, 0};
    EXPECT_EQ(wide::sat(box, a, box, b).depth, 1);
}

TEST(wide_contact, the_deepest_box_pair_of_two_shapes_is_found_and_far_bodies_miss) {
    const std::array<combat::hit_box, 2> one{combat::hit_box{-5, -20, -5, 10, 40, 10},
                                             combat::hit_box{-30, -5, -5, 60, 10, 10}};
    const auto s = wide::shape_of(one, 10);
    ASSERT_EQ(s.boxes.size(), 2u);
    EXPECT_EQ(s.boxes[0].centre, (wide::vec{0, 0, 0}));
    EXPECT_EQ(s.boxes[0].half, (wide::vec{5 * 256, 20 * 256, 5 * 256}));
    EXPECT_EQ(s.thin, 10 * 256);
    wide::pose a, b;
    b.at = {0, 0, 9 * 256}; // b rides high: only just in the long side box's reach
    const auto o = wide::touch(s, a, s, b);
    ASSERT_TRUE(o.hit);
    EXPECT_GE(o.depth, 1);
    EXPECT_GE(o.box_a, 0);
    EXPECT_GE(o.box_b, 0);
    b.at = {0, 0, 100000};
    EXPECT_FALSE(wide::touch(s, a, s, b).hit);
    // The deepest: moved a little the box pair that overlaps most is the one named.
    b.at = {0, 0, 0};
    const auto deep = wide::touch(s, a, s, b);
    ASSERT_TRUE(deep.hit);
    EXPECT_EQ(deep.box_a, 0); // the first of equal depth, the two tall boxes
    EXPECT_EQ(deep.box_b, 0);
}

TEST(wide_contact,
     a_box_of_no_thickness_counts_for_one_unit_so_that_a_frame_is_not_cut_to_the_most) {
    // A plane and a point (sizes of 0 are allowed in a pack's boxes): a shape's thinnest side is
    // never below a unit, so a body at the speed of a ship needs a few parts, not thousands.
    const std::array<combat::hit_box, 1> plane{combat::hit_box{-50, -50, 0, 100, 100, 0}};
    const std::array<combat::hit_box, 1> point{combat::hit_box{0, 0, 0, 0, 0, 0}};
    EXPECT_EQ(wide::shape_of(plane, 1).thin, 256);
    EXPECT_EQ(wide::shape_of(point, 1).thin, 256);
    // 40 units of travel in a frame against a thinnest side of a unit: 80 parts' worth, held to
    // the cap and no more (before the floor it was 20,480 and the pair was swept at every one).
    EXPECT_EQ(wide::substeps(40 * 256, wide::shape_of(plane, 1).thin, 4096), 80);
}

TEST(wide_contact, a_shape_with_no_boxes_is_one_cube_and_the_numbers_of_a_shape_make_sense) {
    const auto cube = wide::shape_of({}, 10);
    ASSERT_EQ(cube.boxes.size(), 1u);
    EXPECT_EQ(cube.boxes[0].half, (wide::vec{2560, 2560, 2560}));
    EXPECT_EQ(cube.thin, 5120);
    // The radius of gyration of a solid cube of half side h is h * sqrt(2/3): 0.8165 h.
    EXPECT_NEAR(static_cast<double>(cube.gyration), 2560 * 0.8165, 2560 * 0.01);
    // The bound holds every corner.
    EXPECT_GE(cube.bound, 2560 * 17 / 10);
    // A long thin box.
    const std::array<combat::hit_box, 1> rod{combat::hit_box{-5, -100, -5, 10, 200, 10}};
    const auto r = wide::shape_of(rod, 1);
    // (a rod: about its middle the square of its length over twelve, two thirds of the mean square
    // radius)
    EXPECT_NEAR(static_cast<double>(r.gyration), 47.3 * 256, 47.3 * 256 * 0.01);
    EXPECT_EQ(r.thin, 10 * 256);
}

TEST(wide_contact, substeps_keep_a_step_to_half_the_thinnest_side) {
    EXPECT_EQ(wide::substeps(0, 1000, 8), 1);
    EXPECT_EQ(wide::substeps(500, 1000, 8), 1);
    EXPECT_EQ(wide::substeps(501, 1000, 8), 2);
    EXPECT_EQ(wide::substeps(-4000, 1000, 100), 8);
    EXPECT_EQ(wide::substeps(1000000, 1000, 8), 8);
    EXPECT_EQ(wide::substeps(10, 0, 5), 5);
    EXPECT_EQ(wide::substeps(10, 100, 0), 1);
}

namespace {

/// Every box of every model of The Long Ebb's `content/hit_boxes.json`, as the flat world's boxes.
std::vector<combat::hit_box> long_ebb_boxes() {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/games/long_ebb/content/hit_boxes.json");
    const auto tables = nlohmann::json::parse(in);
    std::vector<combat::hit_box> out;
    const auto take = [&](const nlohmann::json& list) {
        for (const auto& b : list) {
            combat::hit_box box;
            box.x = b.at("from").at(0).get<std::int16_t>();
            box.y = b.at("from").at(1).get<std::int16_t>();
            box.z = b.at("from").at(2).get<std::int16_t>();
            box.dx = b.at("size").at(0).get<std::int16_t>();
            box.dy = b.at("size").at(1).get<std::int16_t>();
            box.dz = b.at("size").at(2).get<std::int16_t>();
            out.push_back(box);
        }
    };
    for (const auto& model : tables.at("player"))
        take(model);
    for (const auto& file : tables.at("species"))
        for (const auto& model : file)
            take(model);
    return out;
}

} // namespace

TEST(wide_contact, a_shot_meets_every_box_of_every_model_from_sixty_four_directions_at_any_speed) {
    const auto boxes = long_ebb_boxes();
    ASSERT_GT(boxes.size(), 20u);
    rng g(0xC0DE0002);
    std::vector<wide::vec> directions;
    for (int i = 0; i < 64; ++i)
        directions.push_back(random_direction(g));
    int tried = 0;
    for (const auto& box : boxes) {
        if (box.dx <= 0 || box.dy <= 0 || box.dz <= 0)
            continue;
        const auto s = wide::shape_of(std::span<const combat::hit_box>(&box, 1), 1);
        const std::int32_t radius = (tried % 2) ? 0 : 256;
        wide::pose p;
        p.at = {static_cast<std::int32_t>(g.between(-1000000, 1000000)),
                static_cast<std::int32_t>(g.between(-1000000, 1000000)),
                static_cast<std::int32_t>(g.between(-1000000, 1000000))};
        p.facing = random_facing(g);
        const wide::vec centre = world_of(p, widen(s.boxes[0].centre));
        for (const std::int64_t speed :
             {std::int64_t{8000}, std::int64_t{32000}, std::int64_t{320000}}) {
            for (const auto& d : directions) {
                // The step ends in the middle of the box and starts a step's length back along d.
                const wide::vec from{static_cast<std::int32_t>(centre.x + (d.x * speed >> 30)),
                                     static_cast<std::int32_t>(centre.y + (d.y * speed >> 30)),
                                     static_cast<std::int32_t>(centre.z + (d.z * speed >> 30))};
                const auto h = wide::segment(from, centre, radius, s, p);
                ASSERT_TRUE(h.hit) << "speed " << speed;
                EXPECT_EQ(h.box, 0);
                EXPECT_LE(h.t, 65536u);
                ++tried;
            }
        }
    }
    EXPECT_GT(tried, 4000);
}

TEST(wide_contact, a_shot_enters_at_the_face_it_crosses_and_reports_where) {
    rng g(0xC0DE0003);
    const combat::hit_box one{-100, -200, -50, 200, 400, 100};
    const auto s = wide::shape_of(std::span<const combat::hit_box>(&one, 1), 1);
    for (int i = 0; i < 500; ++i) {
        wide::pose p;
        p.at = {static_cast<std::int32_t>(g.between(-100000, 100000)),
                static_cast<std::int32_t>(g.between(-100000, 100000)), 0};
        p.facing = random_facing(g);
        const auto d = random_direction(g);
        const wide::vec from{static_cast<std::int32_t>(p.at.x + (d.x >> 10)),
                             static_cast<std::int32_t>(p.at.y + (d.y >> 10)),
                             static_cast<std::int32_t>(p.at.z + (d.z >> 10))};
        const auto h = wide::segment(from, p.at, 0, s, p);
        ASSERT_TRUE(h.hit);
        ASSERT_GT(h.t, 0u); // the start is outside: 2^20 fine away
        // The entry point is on the surface: one local coordinate at its half extent, none beyond.
        const real f = static_cast<real>(h.t) / 65536.0L;
        const wide::vec64 at{static_cast<i64>(from.x + (p.at.x - from.x) * f) - p.at.x,
                             static_cast<i64>(from.y + (p.at.y - from.y) * f) - p.at.y,
                             static_cast<i64>(from.z + (p.at.z - from.z) * f) - p.at.z};
        const auto local = wide::unrotate(p.facing, at);
        const std::array<i64, 3> v{local.x, local.y, local.z},
            half{s.boxes[0].half.x, s.boxes[0].half.y, s.boxes[0].half.z};
        i64 on = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_LE(std::abs(v[k]), half[k] + 40);
            if (std::abs(std::abs(v[k]) - half[k]) <= 40)
                ++on;
        }
        EXPECT_GE(on, 1);
        // The normal faces the shot: against its direction.
        const real along = static_cast<real>(h.normal.x) * (p.at.x - from.x) +
                           static_cast<real>(h.normal.y) * (p.at.y - from.y) +
                           static_cast<real>(h.normal.z) * (p.at.z - from.z);
        EXPECT_LT(along, 0);
    }
    // Started inside: a hit at 0 with the normal against the way it goes.
    wide::pose p;
    const auto inside = wide::segment({0, 0, 0}, {1000, 0, 0}, 0, s, p);
    ASSERT_TRUE(inside.hit);
    EXPECT_EQ(inside.t, 0u);
    EXPECT_EQ(inside.normal, (wide::vec{-wide::one, 0, 0}));
    // Not reaching: a segment that stops short of the box.
    EXPECT_FALSE(wide::segment({-100000, 0, 0}, {-60000, 0, 0}, 0, s, p).hit);
    // Reaching with its radius.
    EXPECT_TRUE(wide::segment({-100000, 0, 0}, {-25700, 0, 0}, 256, s, p).hit);
    EXPECT_FALSE(wide::segment({-100000, 0, 0}, {-25900, 0, 0}, 128, s, p).hit);
}

TEST(wide_contact, a_shot_offset_by_its_radius_and_a_little_misses_every_face_of_every_box) {
    const auto boxes = long_ebb_boxes();
    rng g(0xC0DE0004);
    int tried = 0;
    for (const auto& box : boxes) {
        if (box.dx <= 0 || box.dy <= 0 || box.dz <= 0)
            continue;
        const auto s = wide::shape_of(std::span<const combat::hit_box>(&box, 1), 1);
        const std::array<i64, 3> half{s.boxes[0].half.x, s.boxes[0].half.y, s.boxes[0].half.z};
        const std::array<i64, 3> mid{s.boxes[0].centre.x, s.boxes[0].centre.y, s.boxes[0].centre.z};
        for (int d = 0; d < 64; ++d) {
            const std::int32_t radius = static_cast<std::int32_t>(g.between(0, 600));
            const bool square =
                d % 4 == 0; // boxes squared to the world: the margin is 2 fine units
            wide::pose p;
            p.at = {static_cast<std::int32_t>(g.between(-100000, 100000)),
                    static_cast<std::int32_t>(g.between(-100000, 100000)),
                    static_cast<std::int32_t>(g.between(-100000, 100000))};
            p.facing = square ? wide::identity() : random_facing(g);
            const i64 margin = radius + (square ? 2 : 4);
            const std::size_t face = static_cast<std::size_t>(d % 6) / 2;
            const i64 side = (d % 2) ? 1 : -1;
            std::array<wide::vec64, 2> ends{};
            for (auto& e : ends) {
                std::array<i64, 3> c{g.between(-400000, 400000), g.between(-400000, 400000),
                                     g.between(-400000, 400000)};
                c[face] = mid[face] + side * (half[face] + margin + g.between(0, 300000));
                e = {c[0], c[1], c[2]};
            }
            const auto a = world_of(p, ends[0]), b = world_of(p, ends[1]);
            EXPECT_FALSE(wide::segment(a, b, radius, s, p).hit)
                << "face " << face << " radius " << radius;
            ++tried;
        }
    }
    EXPECT_GT(tried, 1000);
}

namespace {

/// The kinetic energy of the two bodies, mass times the square of the speed over two, in long
/// numbers.
real energy_of(const wide::motion& a, const wide::motion& b) {
    const auto e = [](const wide::motion& m) {
        return 0.5L * m.mass *
               (static_cast<real>(m.velocity.x) * m.velocity.x +
                static_cast<real>(m.velocity.y) * m.velocity.y +
                static_cast<real>(m.velocity.z) * m.velocity.z);
    };
    return e(a) + e(b);
}

wide::vec plus(const wide::vec& a, const wide::vec& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

/// The bodies after a response.
std::pair<wide::motion, wide::motion> after(const wide::motion& a, const wide::motion& b,
                                            const wide::response& r) {
    auto na = a, nb = b;
    na.velocity = plus(a.velocity, r.dv_a);
    nb.velocity = plus(b.velocity, r.dv_b);
    return {na, nb};
}

/// A scripted bump: two random overlapping boxes, random masses and velocities.
struct bump {
    wide::overlap o;
    wide::motion a, b;
    wide::contact_numbers n;
};

bump random_bump(rng& g) {
    for (;;) {
        const auto c = random_pair(g);
        auto o = wide::sat(c.a, c.pa, c.b, c.pb);
        if (!o.hit)
            continue;
        bump out;
        out.o = o;
        const auto mass = [&]() {
            return static_cast<std::int32_t>(g.between(0, 2) == 0 ? g.between(1, 65535)
                                                                  : g.between(100, 4000));
        };
        out.a.mass = mass();
        out.b.mass = mass();
        out.a.gyration = g.between(2000, 90000);
        out.b.gyration = g.between(2000, 90000);
        out.a.where = c.pa;
        out.b.where = c.pb;
        const auto speed = [&]() { return static_cast<std::int32_t>(g.between(-300000, 300000)); };
        out.a.velocity = {speed(), speed(), speed()};
        out.b.velocity = {speed(), speed(), speed()};
        out.n.restitution = static_cast<int>(g.between(0, 1000));
        out.n.friction = static_cast<int>(g.between(0, 600));
        out.n.spin_scale = static_cast<int>(g.between(0, 1000));
        out.n.spin_cap = static_cast<std::uint32_t>(g.between(0, 4000000));
        out.n.scrape_speed = 20000;
        return out;
    }
}

} // namespace

TEST(wide_contact, a_bump_keeps_momentum_and_adds_no_energy_whatever_the_masses) {
    rng g(0xC0DE0005);
    int closing = 0;
    for (int i = 0; i < 4000; ++i) {
        const auto k = random_bump(g);
        const auto r = wide::resolve(k.o, k.a, k.b, k.n);
        const auto [na, nb] = after(k.a, k.b, r);
        if (r.closing > 0) {
            ++closing;
            const i64 total = static_cast<i64>(k.a.mass) + k.b.mass;
            const i64 dpx =
                static_cast<i64>(k.a.mass) * r.dv_a.x + static_cast<i64>(k.b.mass) * r.dv_b.x;
            const i64 dpy =
                static_cast<i64>(k.a.mass) * r.dv_a.y + static_cast<i64>(k.b.mass) * r.dv_b.y;
            const i64 dpz =
                static_cast<i64>(k.a.mass) * r.dv_a.z + static_cast<i64>(k.b.mass) * r.dv_b.z;
            EXPECT_LE(std::abs(dpx), total) << i;
            EXPECT_LE(std::abs(dpy), total) << i;
            EXPECT_LE(std::abs(dpz), total) << i;
            // Energy: no more than before, plus what the rounding of the velocities can give.
            const real bound = static_cast<real>(total) * 6 * (600000 + 8);
            EXPECT_LE(energy_of(na, nb), energy_of(k.a, k.b) + bound) << i;
        } else {
            EXPECT_EQ(r.dv_a, wide::vec{}) << i;
            EXPECT_EQ(r.dv_b, wide::vec{}) << i;
            EXPECT_EQ(r.impulse, 0);
        }
        // The spin kick is held to the cap about each axis.
        const i64 cap = k.n.spin_cap;
        for (const auto& s : {r.dspin_a, r.dspin_b}) {
            EXPECT_LE(std::abs(static_cast<i64>(s.x)), cap);
            EXPECT_LE(std::abs(static_cast<i64>(s.y)), cap);
            EXPECT_LE(std::abs(static_cast<i64>(s.z)), cap);
        }
        // The push separates the pair along the normal by about the depth and one more, never more
        // than three beyond.
        const real push =
            (static_cast<real>(r.push_a.x) - r.push_b.x) * k.o.normal.x / 1073741824.0L +
            (static_cast<real>(r.push_a.y) - r.push_b.y) * k.o.normal.y / 1073741824.0L +
            (static_cast<real>(r.push_a.z) - r.push_b.z) * k.o.normal.z / 1073741824.0L;
        EXPECT_GE(push, static_cast<real>(k.o.depth) - 1);
        EXPECT_LE(push, static_cast<real>(k.o.depth) + 3);
        // The lighter moves further.
        const auto size = [](const wide::vec& v) {
            return std::abs(static_cast<i64>(v.x)) + std::abs(static_cast<i64>(v.y)) +
                   std::abs(static_cast<i64>(v.z));
        };
        if (k.a.mass > 4 * static_cast<i64>(k.b.mass) && k.o.depth > 40) {
            EXPECT_LT(size(r.push_a), size(r.push_b));
        }
    }
    EXPECT_GT(closing, 1000);
}

TEST(wide_contact,
     with_no_restitution_the_pair_stops_closing_and_with_full_restitution_it_rebounds) {
    rng g(0xC0DE0006);
    for (int i = 0; i < 1000; ++i) {
        auto k = random_bump(g);
        k.n.friction = 0;
        const auto normal = [&](const wide::motion& a, const wide::motion& b) {
            const real vx = static_cast<real>(a.velocity.x) - b.velocity.x,
                       vy = static_cast<real>(a.velocity.y) - b.velocity.y,
                       vz = static_cast<real>(a.velocity.z) - b.velocity.z;
            return (vx * k.o.normal.x + vy * k.o.normal.y + vz * k.o.normal.z) / 1073741824.0L;
        };
        const real before = normal(k.a, k.b);
        for (const int e : {0, 1000}) {
            k.n.restitution = e;
            const auto r = wide::resolve(k.o, k.a, k.b, k.n);
            const auto [na, nb] = after(k.a, k.b, r);
            if (before >= 0) {
                EXPECT_EQ(r.closing, 0);
                continue;
            }
            const real now = normal(na, nb);
            // Rounding of the three components, of each of the two bodies, and of the normal.
            EXPECT_NEAR(static_cast<double>(now), static_cast<double>(e == 0 ? 0 : -before), 6.0)
                << i << " e " << e;
            if (e == 1000) {
                const real was = energy_of(k.a, k.b), is = energy_of(na, nb);
                const i64 total = static_cast<i64>(k.a.mass) + k.b.mass;
                EXPECT_NEAR(static_cast<double>(is), static_cast<double>(was),
                            static_cast<double>(total * 6 * (600000 + 8)));
            }
        }
    }
}

TEST(wide_contact, the_two_halves_of_a_bump_swap_when_the_bodies_do) {
    rng g(0xC0DE0007);
    for (int i = 0; i < 1000; ++i) {
        const auto k = random_bump(g);
        const auto r = wide::resolve(k.o, k.a, k.b, k.n);
        auto flipped = k.o;
        flipped.normal = {-k.o.normal.x, -k.o.normal.y, -k.o.normal.z};
        std::swap(flipped.box_a, flipped.box_b);
        const auto s = wide::resolve(flipped, k.b, k.a, k.n);
        EXPECT_EQ(s.dv_a, r.dv_b);
        EXPECT_EQ(s.dv_b, r.dv_a);
        EXPECT_EQ(s.dspin_a, r.dspin_b);
        EXPECT_EQ(s.dspin_b, r.dspin_a);
        EXPECT_EQ(s.push_a, r.push_b);
        EXPECT_EQ(s.push_b, r.push_a);
        EXPECT_EQ(s.impulse, r.impulse);
        EXPECT_EQ(s.scrape, r.scrape);
        EXPECT_EQ(wide::ram_damage(r.closing, k.a.mass, k.b.mass, k.n),
                  wide::ram_damage(r.closing, k.b.mass, k.a.mass, k.n));
    }
}

TEST(wide_contact, no_overlap_gives_no_response) {
    const wide::overlap none;
    wide::motion a, b;
    a.mass = b.mass = 100;
    a.velocity = {1000, 0, 0};
    const auto r = wide::resolve(none, a, b, {});
    EXPECT_EQ(r.dv_a, wide::vec{});
    EXPECT_EQ(r.push_a, wide::vec{});
    EXPECT_EQ(r.impulse, 0);
}

namespace {

/// The numbers of the worked examples: speeds in units of 4096 fine a frame, standing for a metre
/// a second, so that the tug's 67 m/s closing is 274432.
constexpr std::int32_t metre = 4096;

wide::contact_numbers worked_numbers() {
    wide::contact_numbers n;
    n.restitution = 300;
    n.friction = 200;
    n.spin_scale = 250;
    n.spin_cap = 4000000; // about 15 degrees a second at sixty frames a second is 3.0 million
    n.scrape_speed = 10 * metre;
    n.damage_ref_speed = 67 * metre;
    n.damage_ref = 80;
    n.damage_cap = 120;
    n.damage_floor_speed = 20 * metre;
    n.damage_ref_mass = 441;
    return n;
}

/// The tug (mass 512) met by the hammer (mass 3200) on the hammer's flat face: the normal runs from
/// the hammer to the tug, along -y.
struct worked {
    wide::motion tug, hammer;
    wide::overlap o;
    worked() {
        tug.mass = 512;
        hammer.mass = 3200;
        tug.gyration = hammer.gyration = 307 * 256;
        hammer.where.at = {0, 400 * 256, 0};
        o.hit = true;
        o.depth = 2 * 256;
        o.normal = {0, -wide::one, 0};
        o.point = {-60 * 256, 200 * 256, 0};
    }
};

} // namespace

TEST(wide_contact,
     a_head_on_hammer_throws_the_tug_back_75_and_loses_12_as_the_worked_example_says) {
    worked w;
    w.hammer.velocity = {0, -67 * metre, 0}; // charging at the tug, which is still
    const auto n = worked_numbers();
    const auto r = wide::resolve(w.o, w.tug, w.hammer, n);
    const double tug_dv = -static_cast<double>(r.dv_a.y) / metre;
    const double hammer_dv = static_cast<double>(r.dv_b.y) / metre;
    RecordProperty("tug_dv_m_per_s", std::to_string(tug_dv));
    RecordProperty("hammer_dv_m_per_s", std::to_string(hammer_dv));
    EXPECT_NEAR(tug_dv, 75.09, 75.09 * 0.02);
    EXPECT_NEAR(hammer_dv, 12.01, 12.01 * 0.02);
    EXPECT_EQ(r.dv_a.x, 0);
    EXPECT_EQ(r.dv_a.z, 0);
    EXPECT_EQ(r.closing, 67 * metre);
    EXPECT_FALSE(r.scrape);
    // The tug ends 20 m/s ahead of the hammer in the way away from it.
    const double away = (-tug_dv) - (-67.0 + hammer_dv);
    EXPECT_NEAR(away, -20.0, 1.0);
    // The damage: the reference ram, 80 points.
    EXPECT_NEAR(wide::ram_damage(r.closing, 512, 3200, n), 80, 1);
    // A hit on the tug's port side turns it to the left (a negative yaw), and not about the others
    // much.
    EXPECT_LT(r.dspin_a.z, 0);
    EXPECT_GT(std::abs(r.dspin_a.z), 0);
    EXPECT_LE(std::abs(static_cast<i64>(r.dspin_a.z)), static_cast<i64>(n.spin_cap));
    // With no spin cap there is no spin.
    auto flat = n;
    flat.spin_cap = 0;
    const auto still = wide::resolve(w.o, w.tug, w.hammer, flat);
    EXPECT_EQ(still.dspin_a, wide::vec{});
    EXPECT_EQ(still.dspin_b, wide::vec{});
    // The push: the tug (the lighter) moves most, and the pair end 1 unit apart.
    EXPECT_GT(-r.push_a.y, r.push_b.y);
    EXPECT_NEAR(static_cast<double>(r.push_b.y - r.push_a.y), static_cast<double>(w.o.depth + 1),
                1.0);
}

TEST(wide_contact, a_glance_at_twenty_degrees_keeps_most_of_the_speed_and_scrapes) {
    worked w;
    const auto turn20 = static_cast<wide::angle>((std::uint64_t{20} << 32) / 360);
    const i64 along = static_cast<i64>(67) * metre * wide::cos30(turn20) / wide::one;
    const i64 into = static_cast<i64>(67) * metre * wide::sin30(turn20) / wide::one;
    w.tug.velocity = {static_cast<std::int32_t>(along), static_cast<std::int32_t>(into), 0};
    auto n = worked_numbers();
    const auto speed_of = [](const wide::vec& v) {
        return static_cast<double>(wide::length({v.x, v.y, v.z}));
    };

    // Without friction the plan's figures: 26 m/s sideways, 94 % of the speed kept, 9 damage
    // points.
    n.friction = 0;
    const auto free = wide::resolve(w.o, w.tug, w.hammer, n);
    const double sideways = static_cast<double>(-free.dv_a.y) / metre;
    const double kept_free =
        speed_of({w.tug.velocity.x + free.dv_a.x, w.tug.velocity.y + free.dv_a.y, 0}) /
        speed_of(w.tug.velocity);
    RecordProperty("glance_dv_m_per_s", std::to_string(sideways));
    RecordProperty("glance_speed_kept_without_friction", std::to_string(kept_free));
    EXPECT_NEAR(sideways, 25.7, 25.7 * 0.02);
    EXPECT_GE(kept_free, 0.94);
    EXPECT_NEAR(wide::ram_damage(free.closing, 512, 3200, n), 9, 1);
    EXPECT_TRUE(free.scrape); // 63 m/s sliding

    // With the pack's friction of 0.2 the slide costs more: measured, and held to a floor.
    n.friction = 200;
    const auto rough = wide::resolve(w.o, w.tug, w.hammer, n);
    const double kept_rough =
        speed_of({w.tug.velocity.x + rough.dv_a.x, w.tug.velocity.y + rough.dv_a.y, 0}) /
        speed_of(w.tug.velocity);
    const double forward_rough =
        static_cast<double>(w.tug.velocity.x + rough.dv_a.x) / w.tug.velocity.x;
    RecordProperty("glance_speed_kept_with_friction", std::to_string(kept_rough));
    RecordProperty("glance_along_surface_kept_with_friction", std::to_string(forward_rough));
    EXPECT_GE(kept_rough, 0.84);
    EXPECT_LT(kept_rough, kept_free);
    // The friction never turns the slide round.
    EXPECT_GE(w.tug.velocity.x + rough.dv_a.x, 0);
    // A slide that friction can stop in full ends with no slide left: a light brush at 1 m/s into
    // the face.
    worked slow;
    slow.tug.velocity = {20 * metre, 1 * metre, 0};
    n.friction = 1000;
    const auto grip = wide::resolve(slow.o, slow.tug, slow.hammer, n);
    EXPECT_GE(slow.tug.velocity.x + grip.dv_a.x, 0);
}

TEST(wide_contact, damage_has_a_floor_a_cap_and_grows_with_speed_and_mass) {
    const auto n = worked_numbers();
    EXPECT_EQ(wide::ram_damage(19 * metre, 512, 3200, n), 0);
    EXPECT_EQ(wide::ram_damage(0, 512, 3200, n), 0);
    EXPECT_EQ(wide::ram_damage(-5, 512, 3200, n), 0);
    EXPECT_EQ(wide::ram_damage(1000 * metre, 512, 3200, n), 120);
    EXPECT_EQ(wide::ram_damage(std::numeric_limits<std::int32_t>::max(), 65535, 65535, n), 120);
    int before = 0;
    for (std::int32_t speed = 20 * metre; speed <= 200 * metre; speed += 5 * metre) {
        const int d = wide::ram_damage(speed, 512, 3200, n);
        EXPECT_GE(d, before);
        before = d;
    }
    EXPECT_GT(wide::ram_damage(67 * metre, 3200, 3200, n),
              wide::ram_damage(67 * metre, 512, 512, n));
    EXPECT_EQ(wide::ram_damage(67 * metre, 512, 3200, n),
              wide::ram_damage(67 * metre, 3200, 512, n));
}

namespace {

/// A hash of the numbers of one response, folded into `h` (FNV-1a over 64-bit words).
void fold(std::uint64_t& h, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        h ^= (v >> (8 * i)) & 0xFF;
        h *= 0x100000001B3ull;
    }
}

void fold(std::uint64_t& h, const wide::vec& v) {
    fold(h, static_cast<std::uint64_t>(static_cast<std::int64_t>(v.x)));
    fold(h, static_cast<std::uint64_t>(static_cast<std::int64_t>(v.y)));
    fold(h, static_cast<std::uint64_t>(static_cast<std::int64_t>(v.z)));
}

} // namespace

TEST(wide_contact, a_thousand_scripted_bumps_come_out_the_same_on_every_compiler) {
    rng g(0xC0DE0008);
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (int i = 0; i < 1000; ++i) {
        const auto k = random_bump(g);
        const auto r = wide::resolve(k.o, k.a, k.b, k.n);
        fold(h, static_cast<std::uint64_t>(k.o.depth));
        fold(h, k.o.normal);
        fold(h, k.o.point);
        fold(h, r.dv_a);
        fold(h, r.dv_b);
        fold(h, r.dspin_a);
        fold(h, r.dspin_b);
        fold(h, r.push_a);
        fold(h, r.push_b);
        fold(h, static_cast<std::uint64_t>(r.impulse));
        fold(h, static_cast<std::uint64_t>(r.closing));
        fold(h, r.scrape ? 1 : 0);
        fold(h, static_cast<std::uint64_t>(
                    wide::ram_damage(r.closing, k.a.mass, k.b.mass, worked_numbers())));
    }
    EXPECT_EQ(h, 0x84ac169773089759ull) << std::hex << h;
}

namespace {

/// The tug's cube (half side 10 units) and the hammer's flat slab (half sides 400, 100 and 100
/// units).
struct cube_and_slab {
    wide::shape cube, slab;
    cube_and_slab() {
        const std::array<combat::hit_box, 1> c{combat::hit_box{-10, -10, -10, 20, 20, 20}};
        const std::array<combat::hit_box, 1> s{combat::hit_box{-400, -100, -100, 800, 200, 200}};
        cube = wide::shape_of(c, 1);
        slab = wide::shape_of(s, 1);
    }
    /// The cube's pose when it sits `x` units along the slab's face and a little way into it.
    static wide::pose cube_at(int x) {
        wide::pose p;
        p.at = {x * 256, -(100 + 10) * 256 + 512, 0}; // 2 units into the slab's near face
        return p;
    }
};

} // namespace

TEST(wide_contact, a_flat_hit_is_where_the_faces_overlap_whichever_body_is_a) {
    cube_and_slab w;
    for (const int x : {-300, 0, 300}) {
        const auto cube_pose = cube_and_slab::cube_at(x);
        const wide::pose slab_pose;
        const auto one = wide::touch(w.cube, cube_pose, w.slab, slab_pose);
        const auto two = wide::touch(w.slab, slab_pose, w.cube, cube_pose);
        ASSERT_TRUE(one.hit) << x;
        ASSERT_TRUE(two.hit) << x;
        EXPECT_EQ(one.point, two.point) << "x " << x;
        EXPECT_EQ(one.point.x, x * 256) << x;
        EXPECT_EQ(one.point.z, 0) << x;
        // Along the normal, between the cube's far face and the slab's near face.
        EXPECT_GE(one.point.y, -100 * 256 - 512);
        EXPECT_LE(one.point.y, -100 * 256 + 512);
        EXPECT_EQ(one.normal.y, -two.normal.y);
    }
}

TEST(wide_contact,
     a_flat_hit_at_the_hammers_middle_gives_no_yaw_to_either_and_off_middle_the_right_sign) {
    cube_and_slab w;
    wide::contact_numbers n;
    n.spin_cap = 1000000000;
    n.restitution = 300;
    const auto yaw_of = [&](int x, bool cube_first) {
        wide::motion tug, hammer;
        tug.mass = 512, hammer.mass = 3200;
        tug.gyration = hammer.gyration = 307 * 256;
        tug.where.at = cube_and_slab::cube_at(x).at;
        tug.velocity = {0, 6 * 4096, 0}; // charging into the slab's near face
        const auto o = cube_first ? wide::touch(w.cube, tug.where, w.slab, hammer.where)
                                  : wide::touch(w.slab, hammer.where, w.cube, tug.where);
        EXPECT_TRUE(o.hit);
        const auto r =
            cube_first ? wide::resolve(o, tug, hammer, n) : wide::resolve(o, hammer, tug, n);
        return cube_first ? std::pair{r.dspin_a.z, r.dspin_b.z}
                          : std::pair{r.dspin_b.z, r.dspin_a.z};
    };
    for (const bool first : {true, false}) {
        const auto centre = yaw_of(0, first);
        EXPECT_EQ(centre.first, 0) << first;
        EXPECT_EQ(centre.second, 0) << first;
        // Off the middle the cube is still hit where it sits (no yaw for it: the arm is along the
        // force), and the slab turns, one way for one side and the other for the other.
        const auto right = yaw_of(300, first), left = yaw_of(-300, first);
        EXPECT_EQ(right.first, 0) << first;
        EXPECT_EQ(left.first, 0) << first;
        EXPECT_LT(right.second, 0) << first;
        EXPECT_GT(left.second, 0) << first;
        EXPECT_EQ(right.second, -left.second) << first;
        EXPECT_LT(std::abs(right.second), 1000000000) << "at the cap, where a wrong point hides";
    }
}

TEST(wide_contact, a_corner_hit_stays_on_the_slab_and_a_segment_through_a_thin_box_is_found) {
    cube_and_slab w;
    wide::pose tilted = cube_and_slab::cube_at(0);
    tilted.facing = wide::from_angles(0x2000'0000u, 0, 0x2000'0000u);
    tilted.at.y = -(100 + 16) * 256 + 256;
    const auto o = wide::touch(w.cube, tilted, w.slab, wide::pose{});
    ASSERT_TRUE(o.hit);
    EXPECT_LE(std::abs(o.point.x), 400 * 256);
    // A thin box (2 units) crossed by a segment far longer than the box and than 32 bits.
    const std::array<combat::hit_box, 1> sheet{combat::hit_box{-1, -50, -50, 2, 100, 100}};
    const auto thin = wide::shape_of(sheet, 1);
    const auto hit = wide::segment({-2000000000, 0, 0}, {2000000000, 0, 0}, 0, thin, wide::pose{});
    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(static_cast<double>(hit.t), 32768.0, 2.0);
    EXPECT_EQ(hit.normal, (wide::vec{-wide::one, 0, 0}));
    // Bodies a whole 32-bit range apart do not overflow the sphere check.
    wide::pose far_a, far_b;
    far_a.at.x = std::numeric_limits<std::int32_t>::max();
    far_b.at.x = std::numeric_limits<std::int32_t>::min();
    EXPECT_FALSE(wide::touch(thin, far_a, thin, far_b).hit);
    EXPECT_FALSE(wide::is_near(thin, far_a, thin, far_b, 1 << 28));
}

TEST(wide_contact, substeps_saturate_at_the_ends_of_the_whole_numbers) {
    constexpr i64 lowest = std::numeric_limits<i64>::min(), top = std::numeric_limits<i64>::max();
    EXPECT_EQ(wide::substeps(lowest, 1000, 8), 8);
    EXPECT_EQ(wide::substeps(lowest + 1, 1000, 8), 8);
    EXPECT_EQ(wide::substeps(-(i64{1} << 62), 1000, 8), 8);
    EXPECT_EQ(wide::substeps(top, 1000, 8), 8);
    EXPECT_EQ(wide::substeps(top, top, 8), 1); // (travel held to 2^60: under the thin side)
    EXPECT_EQ(wide::substeps(1, top, 8), 1);
    EXPECT_EQ(wide::substeps(0, top, 8), 1);
    EXPECT_EQ(wide::substeps(i64{1} << 60, top - 1, 8), 1);
    EXPECT_EQ(wide::substeps(1000, 1000, 8), 2);
}

TEST(wide_contact, a_box_of_no_size_or_a_backwards_one_still_gives_a_radius_of_at_least_one) {
    const std::array<combat::hit_box, 2> none{combat::hit_box{0, 0, 0, 0, 0, 0},
                                              combat::hit_box{0, 0, 0, 0, 0, 0}};
    EXPECT_GE(wide::shape_of(none, 1).gyration, 1);
    EXPECT_GE(wide::shape_of(none, 1).thin, 1);
    const std::array<combat::hit_box, 2> back{combat::hit_box{0, 0, 0, -10, 4, 4},
                                              combat::hit_box{0, 0, 0, 10, -4, 4}};
    const auto s = wide::shape_of(back, 1);
    EXPECT_GE(s.gyration, 1);
    EXPECT_LE(s.gyration, i64{1} << 30);
}

TEST(wide_contact, a_sliding_pair_that_is_moving_apart_scrapes_and_gets_no_impulse) {
    wide::motion a, b;
    a.mass = b.mass = 100;
    a.gyration = b.gyration = 1000;
    wide::overlap o;
    o.hit = true;
    o.depth = 10;
    o.normal = {0, -wide::one, 0};
    a.velocity = {50000, -10, 0}; // sliding fast along x, drifting off along -y
    wide::contact_numbers n;
    n.scrape_speed = 1000;
    const auto r = wide::resolve(o, a, b, n);
    EXPECT_TRUE(r.scrape);
    EXPECT_EQ(r.closing, 0);
    EXPECT_EQ(r.impulse, 0);
    EXPECT_EQ(r.dv_a, wide::vec{});
    wide::motion still = a;
    still.velocity = {500, -10, 0};
    EXPECT_FALSE(wide::resolve(o, still, b, n).scrape);
}

TEST(wide_contact, a_small_kick_keeps_its_spin_where_the_exact_value_is_above_half_a_unit) {
    wide::motion a, b;
    a.mass = b.mass = 100;
    a.gyration = b.gyration = i64{1} << 26;
    wide::overlap o;
    o.hit = true;
    o.depth = 1;
    o.normal = {0, -wide::one, 0};
    o.point = {10000, 0, 0}; // to the side of a, at the origin
    a.velocity = {0, 4096, 0};
    b.where.at = {0, 5000, 0};
    wide::contact_numbers n;
    n.spin_cap = 2000000000;
    n.spin_scale = 250;
    const auto r = wide::resolve(o, a, b, n);
    ASSERT_NE(r.dv_a.y, 0);
    // The exact turn in 2^32 units: arm * dv / k^2 * scale * units a radian.
    const long double k = static_cast<long double>(i64{1} << 26);
    const long double exact =
        10000.0L * static_cast<long double>(r.dv_a.y) / (k * k) * 0.25L * 683565276.0L;
    ASSERT_GT(std::fabs(static_cast<double>(exact)), 0.5);
    EXPECT_NE(r.dspin_a.z, 0);
    EXPECT_NEAR(static_cast<double>(-r.dspin_a.z), static_cast<double>(exact), 1.01);
}

TEST(wide_contact, the_tip_of_a_turning_body_travels_its_arc_and_near_is_a_sphere_check) {
    EXPECT_EQ(wide::tip_travel(0, 100000), 0);
    // A quarter turn of a body 1000 out is an arc of 1570.8.
    EXPECT_EQ(wide::tip_travel(1u << 30, 1000), 1571);
    EXPECT_EQ(wide::tip_travel(static_cast<wide::angle>(-(1 << 30)), 1000), 1571);
    EXPECT_EQ(wide::tip_travel(1u << 30, -5), 0);
    EXPECT_GT(wide::tip_travel(0x7FFFFFFFu, i64{1} << 40), 0); // held, not overflowed
    const auto cube = wide::shape_of({}, 10);
    wide::pose a, b;
    b.at = {20000, 0, 0};
    EXPECT_FALSE(wide::is_near(cube, a, cube, b, 0));
    EXPECT_TRUE(wide::is_near(cube, a, cube, b, 20000));
    b.at = {5000, 0, 0};
    EXPECT_TRUE(wide::is_near(cube, a, cube, b, 0));
    // What `touch` finds, `near` never rules out.
    for (int x = 0; x < 12000; x += 500) {
        b.at = {x, 300, 100};
        if (wide::touch(cube, a, cube, b).hit) {
            EXPECT_TRUE(wide::is_near(cube, a, cube, b, 0)) << x;
        }
    }
}
