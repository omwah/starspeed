#include "games/common/combat/combat.h"
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/manifold.h"
#include "games/common/combat/wide/wide_math.h"
#include "games/common/supply/hit_boxes_json.h"

#include <array>
#include <cstdint>
#include <gtest/gtest.h>

using namespace starspeed::games;
namespace wide = starspeed::games::combat::wide;

// Turned hit boxes. A box may carry a turn (yaw, pitch, roll in 16-bit units) about its own middle.
// Ranges: the box numbers within +-2^26 as for any box; the turn is a Q30 matrix, the products of
// the axis test are the ones `sat` documents (a half extent below 2^26 times a Q30 entry below
// 2^31, summed three ways and with a distance, under 2^61); the inertia sums are in 128 bits.

namespace {

combat::hit_box turned(std::int16_t x, std::int16_t y, std::int16_t z, std::int16_t dx,
                       std::int16_t dy, std::int16_t dz, std::int16_t yaw, std::int16_t pitch,
                       std::int16_t roll) {
    combat::hit_box b{x, y, z, dx, dy, dz};
    b.yaw = yaw, b.pitch = pitch, b.roll = roll;
    return b;
}

constexpr std::int16_t quarter = 16384, eighth = 8192;

} // namespace

TEST(wide_turned_box,
     a_box_turned_an_eighth_makes_contact_at_its_corner_and_not_where_an_aabb_would) {
    // A long thin bar, 4 by 100 by 4 units, turned 45 degrees about the vertical: its tips reach
    // about 35 units to each side and ahead.
    const std::array<combat::hit_box, 1> bar{turned(-2, -50, -2, 4, 100, 4, eighth, 0, 0)};
    const std::array<combat::hit_box, 1> flat{combat::hit_box{-2, -50, -2, 4, 100, 4}};
    const auto s = wide::shape_of(bar, 10), s0 = wide::shape_of(flat, 10);
    ASSERT_TRUE(s.boxes[0].turned);
    ASSERT_FALSE(s0.boxes[0].turned);
    const std::array<combat::hit_box, 1> cube{combat::hit_box{-5, -5, -5, 10, 10, 10}};
    const auto c = wide::shape_of(cube, 10);
    // A cube 30 units to the right and 30 ahead lies on the turned bar (the bar passes through
    // that place) and clear of the axis-aligned bar.
    wide::pose bar_at, cube_at;
    cube_at.at = {30 * 256, 30 * 256, 0};
    EXPECT_TRUE(wide::touch(s, bar_at, c, cube_at).hit);
    EXPECT_FALSE(wide::touch(s0, bar_at, c, cube_at).hit);
    // The end of the axis-aligned bar, 50 ahead, is empty space for the turned one.
    cube_at.at = {0, 50 * 256, 0};
    EXPECT_FALSE(wide::touch(s, bar_at, c, cube_at).hit);
    EXPECT_TRUE(wide::touch(s0, bar_at, c, cube_at).hit);
}

TEST(wide_turned_box, a_quarter_turn_swaps_the_axes_for_mass_and_inertia_exactly) {
    const std::array<combat::hit_box, 2> swapped{combat::hit_box{-10, -40, -5, 20, 80, 10},
                                                 combat::hit_box{20, 0, 0, 6, 12, 30}};
    // The same boxes about the same middles, written with x and y exchanged and turned a quarter
    // about the vertical (the box's own x then lies along the body's y).
    const std::array<combat::hit_box, 2> quarter_turned{
        turned(-40, -10, -5, 80, 20, 10, quarter, 0, 0),
        turned(17, 3, 0, 12, 6, 30, quarter, 0, 0)};
    const auto a = wide::shape_of(swapped, 10), b = wide::shape_of(quarter_turned, 10);
    EXPECT_EQ(a.gyration2, b.gyration2);
    EXPECT_EQ(a.gyration, b.gyration);
    EXPECT_EQ(a.centre_of_mass, b.centre_of_mass);
    EXPECT_EQ(a.thin, b.thin);
    EXPECT_EQ(a.bound, b.bound);
    // The same weights: the parts of a body count the same.
    const wide::shape_parts weighed{true, 0};
    EXPECT_EQ(wide::shape_of(swapped, 10, weighed).weight_all,
              wide::shape_of(quarter_turned, 10, weighed).weight_all);
    // And a bump of the two comes out alike: a cube against the second box's end.
    const std::array<combat::hit_box, 1> cube{combat::hit_box{-5, -5, -5, 10, 10, 10}};
    const auto c = wide::shape_of(cube, 10);
    wide::pose at, other;
    other.at = {24 * 256, 6 * 256, 16 * 256};
    const auto oa = wide::touch(a, at, c, other), ob = wide::touch(b, at, c, other);
    ASSERT_TRUE(oa.hit);
    ASSERT_TRUE(ob.hit);
    EXPECT_EQ(oa.depth, ob.depth);
    EXPECT_EQ(oa.normal, ob.normal);
}

TEST(wide_turned_box, a_turned_box_keeps_its_middle_and_weight_and_a_zero_turn_is_none) {
    const std::array<combat::hit_box, 1> plain{combat::hit_box{-10, -40, -5, 20, 80, 10, 7}};
    const std::array<combat::hit_box, 1> zero{turned(-10, -40, -5, 20, 80, 10, 0, 0, 0)};
    const auto a = wide::shape_of(plain, 10), b = wide::shape_of(zero, 10);
    EXPECT_FALSE(b.boxes[0].turned);
    EXPECT_EQ(a.gyration2, b.gyration2);
    EXPECT_EQ(a.centre_of_mass, b.centre_of_mass);
    const std::array<combat::hit_box, 2> two{combat::hit_box{-10, -40, -5, 20, 80, 10},
                                             combat::hit_box{30, 0, 0, 10, 10, 10}};
    std::array<combat::hit_box, 2> two_turned = two;
    two_turned[0].yaw = eighth, two_turned[0].roll = 3000;
    const auto c = wide::shape_of(two, 10), d = wide::shape_of(two_turned, 10);
    EXPECT_EQ(c.centre_of_mass, d.centre_of_mass);
    EXPECT_EQ(c.bound, d.bound);
    EXPECT_EQ(c.boxes[0].centre, d.boxes[0].centre);
    EXPECT_EQ(c.gyration, d.gyration); // (the isotropic radius does not depend on the turn)
    EXPECT_NE(c.gyration2, d.gyration2);
}

TEST(wide_turned_box,
     the_answers_are_the_same_on_every_run_and_symmetric_with_a_manifold_and_a_sweep) {
    const std::array<combat::hit_box, 1> bar{turned(-2, -50, -2, 4, 100, 4, eighth, 1500, -2000)};
    const std::array<combat::hit_box, 1> cube{combat::hit_box{-5, -5, -5, 10, 10, 10}};
    const auto s = wide::shape_of(bar, 10), c = wide::shape_of(cube, 10);
    wide::pose a, b;
    b.at = {20 * 256, 20 * 256, 0};
    const auto o1 = wide::touch(s, a, c, b), o2 = wide::touch(s, a, c, b);
    ASSERT_TRUE(o1.hit);
    EXPECT_EQ(o1.depth, o2.depth);
    EXPECT_EQ(o1.normal, o2.normal);
    EXPECT_EQ(o1.point, o2.point);
    const auto swapped = wide::touch(c, b, s, a);
    ASSERT_TRUE(swapped.hit);
    // (Symmetric to within the rounding of the Q30 turn: a unit of depth, a part in 2^20 of the
    // normal.)
    EXPECT_NEAR(static_cast<double>(swapped.depth), static_cast<double>(o1.depth), 1.0);
    EXPECT_NEAR(static_cast<double>(swapped.normal.x), -static_cast<double>(o1.normal.x), 1100.0);
    EXPECT_NEAR(static_cast<double>(swapped.normal.y), -static_cast<double>(o1.normal.y), 1100.0);
    EXPECT_NEAR(static_cast<double>(swapped.normal.z), -static_cast<double>(o1.normal.z), 1100.0);
    const auto m = wide::contact_manifold(s, a, c, b, o1, 4);
    EXPECT_GE(m.count, 1);
    // A line along the bar's length strikes it; one well off it does not.
    EXPECT_TRUE(wide::segment({-100 * 256, -100 * 256, 0}, {100 * 256, 100 * 256, 0}, 0, s, a).hit);
    EXPECT_FALSE(wide::segment({100 * 256, 0, 0}, {100 * 256, 100 * 256, 0}, 0, s, a).hit);
}

TEST(wide_turned_box, a_shot_crosses_a_turned_box_where_it_is) {
    // The bar of the first test (turned an eighth): a shot along the body's x at y = 30 units
    // passes through it at x = 30 (the shot starts at x = 10), and misses the same bar unturned.
    const std::array<combat::hit_box, 1> bar{turned(-2, -50, -2, 4, 100, 4, eighth, 0, 0)};
    const std::array<combat::hit_box, 1> flat{combat::hit_box{-2, -50, -2, 4, 100, 4}};
    const auto s = wide::shape_of(bar, 10), s0 = wide::shape_of(flat, 10);
    const wide::pose at;
    const wide::vec from{10 * 256, 30 * 256, 0}, to{100 * 256, 30 * 256, 0};
    const auto hit = wide::segment(from, to, 0, s, at);
    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(static_cast<double>(hit.t), 65536.0 * 17 / 90, 2000.0); // at x of about 27
    EXPECT_FALSE(wide::segment(from, to, 0, s0, at).hit);
}

TEST(wide_turned_box, the_packs_turn_key_is_read_checked_and_left_out_means_none) {
    const auto ok = supply::read_hit_boxes_json(
        R"({"player":[[{"from":[0,0,0],"size":[1,2,3],"turn":[100,-200,300]},{"from":[0,0,0],"size":[1,2,3]}]]})",
        "t");
    ASSERT_TRUE(ok.has_value());
    const auto& boxes = ok->player[0];
    EXPECT_EQ(boxes[0].yaw, 100);
    EXPECT_EQ(boxes[0].pitch, -200);
    EXPECT_EQ(boxes[0].roll, 300);
    EXPECT_EQ(boxes[1].yaw, 0);
    EXPECT_FALSE(supply::read_hit_boxes_json(
                     R"({"player":[[{"from":[0,0,0],"size":[1,2,3],"turn":[1,2]}]]})", "t")
                     .has_value());
    EXPECT_FALSE(supply::read_hit_boxes_json(
                     R"({"player":[[{"from":[0,0,0],"size":[1,2,3],"turn":[1,2,70000]}]]})", "t")
                     .has_value());
}
