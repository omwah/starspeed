// Contact points and part masses of the wide world (the pack's `contact_points` and `part_mass`): a
// hull that lies on another is touched at the corners of the patch and not at one point, so that a
// resting body keeps still where one point would tip it; an off-centre hit still turns a body; the
// boxes of a model weigh what the model gives them, and a body that loses a box has the mass, the
// centre of mass and the radii of gyration of the boxes left.
#include "games/common/combat/wide/manifold.h"
#include "games/common/combat/wide/wide_world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

std::vector<std::uint8_t> weapon_table() {
    return {0x90,          0x01, 100, 0, 0, 0, /*parts*/ 0, 0, 2, 0, /*guidance*/ 0, 1, 0, 0,
            /*speed*/ 100, 100,  200, 0};
}

hit_box box_of(int x, int y, int z, int dx, int dy, int dz, int mass = 0) {
    hit_box b;
    b.x = static_cast<std::int16_t>(x), b.y = static_cast<std::int16_t>(y),
    b.z = static_cast<std::int16_t>(z);
    b.dx = static_cast<std::int16_t>(dx), b.dy = static_cast<std::int16_t>(dy),
    b.dz = static_cast<std::int16_t>(dz);
    b.mass = static_cast<std::uint16_t>(mass);
    return b;
}

/// Models of species 2: 0 a slab (the ground), 1 a plank with a lump on one end (its centre of
/// mass is well toward +y), 2 a hull with two boxes of equal size and masses 1 and 3, 3 a cube.
hit_boxes::lists lists_for_the_test() {
    hit_boxes::lists lists;
    lists.player.assign(2, {});
    lists.species.assign(3, {});
    lists.species[2] = {
        {box_of(-16000, -16000, -100, 32000, 32000, 200)},
        {box_of(-150, -400, -50, 300, 800, 100, 4), box_of(-150, 250, 50, 300, 150, 150, 40)},
        {box_of(-100, -50, -50, 100, 100, 100, 1), box_of(0, -50, -50, 100, 100, 100, 3)},
        {box_of(-50, -50, -50, 100, 100, 100)}};
    return lists;
}

struct rig {
    weapon_stats weapons{weapon_table()};
    hit_boxes boxes;
    core::msc_lcg rng{1};
    environment env;
    rig()
        : boxes(lists_for_the_test()),
          env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}} {
        env.shape.objects = 64;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

fight_world numbers(int points, int parts) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.rigid_contacts = 1;
    n.spin_cap = n.rigid_spin_cap = 400;
    n.spin_about_centre = 2;
    n.restitution = 0;
    n.friction = 0;
    n.contact_points = points;
    n.part_mass = parts;
    return n;
}

struct arena {
    rig r;
    wide::wide_world w;
    explicit arena(const fight_world& n) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].at = {-100000000, 0, 0};
    }
    int add(int model, int mass) {
        const int n = w.allocate();
        auto& o = w.bodies[static_cast<std::size_t>(n)];
        o.set_state(0x205);
        o.model = static_cast<std::uint16_t>(0x100 | model);
        o.hull = 20000;
        o.mass = mass;
        o.radius = static_cast<std::int32_t>(w.shape_of_body(n).bound >> 8);
        return n;
    }
    wide::body& at(int i) { return w.bodies[static_cast<std::size_t>(i)]; }
    void frame() {
        frame_input in;
        w.step(in, nullptr);
    }
};

std::int64_t spin_size(const wide::body& o) {
    return std::max({std::abs(static_cast<std::int64_t>(o.spin.x)),
                     std::abs(static_cast<std::int64_t>(o.spin.y)),
                     std::abs(static_cast<std::int64_t>(o.spin.z))});
}

} // namespace

TEST(wide_parts, boxes_weigh_what_the_model_gives_and_their_volume_where_it_gives_nothing) {
    const auto lists = lists_for_the_test();
    const auto& hull = lists.species[2][2];
    const auto plain = wide::shape_of(hull, 1);
    const auto weighed = wide::shape_of(hull, 1, wide::shape_parts{true, 0});
    // Equal boxes weigh alike by volume: the centre is midway. Masses 1 and 3: a quarter of the way
    // from the heavier box's middle toward the lighter's.
    EXPECT_EQ(plain.centre_of_mass.x, 0);
    EXPECT_NEAR(weighed.centre_of_mass.x, 25 * 256, 2);
    EXPECT_EQ(weighed.weight_all, 4u);
    // No masses given: weighed by volume, the same as without the flag.
    const auto& cube = lists.species[2][3];
    EXPECT_EQ(wide::shape_of(cube, 1, wide::shape_parts{true, 0}).gyration2,
              wide::shape_of(cube, 1).gyration2);
    // The plank and the lump with masses 4 and 40: the centre is toward the lump (not by volume,
    // where the plank is five times as large).
    const auto& lumped = lists.species[2][1];
    EXPECT_GT(wide::shape_of(lumped, 1, wide::shape_parts{true, 0}).centre_of_mass.y,
              wide::shape_of(lumped, 1).centre_of_mass.y + 100 * 256);
}

TEST(wide_parts, a_body_that_loses_a_box_has_its_share_of_mass_and_the_centre_of_what_is_left) {
    arena g(numbers(0, 1));
    const int ship = g.add(2, 4000);
    const auto before = g.w.shape_of_body(ship).centre_of_mass;
    EXPECT_EQ(g.w.mass_of(ship), 4000);
    ASSERT_TRUE(g.w.lose_part(ship, 1)); // the box of three quarters
    EXPECT_EQ(g.w.mass_of(ship), 1000);
    const auto after = g.w.shape_of_body(ship).centre_of_mass;
    EXPECT_NE(before, after);
    EXPECT_EQ(after.x, -50 * 256); // the middle of the box left
    EXPECT_EQ(g.w.shape_of_body(ship).boxes.size(), 1u);
    // The same box twice, the last box, a box that is not there: refused.
    EXPECT_FALSE(g.w.lose_part(ship, 1));
    EXPECT_FALSE(g.w.lose_part(ship, 0));
    EXPECT_FALSE(g.w.lose_part(ship, 7));
    EXPECT_NE(g.w.hash(), [&] {
        arena h(numbers(0, 1));
        h.add(2, 4000);
        return h.w.hash();
    }());
}

TEST(wide_parts, with_the_number_at_0_a_body_keeps_every_box) {
    arena g(numbers(0, 0));
    const int ship = g.add(2, 4000);
    EXPECT_FALSE(g.w.lose_part(ship, 1));
    EXPECT_EQ(g.w.mass_of(ship), 4000);
    EXPECT_EQ(g.w.shape_of_body(ship).boxes.size(), 2u);
}

TEST(wide_parts, a_spinning_body_that_loses_a_box_keeps_the_velocity_of_its_new_centre) {
    arena g(numbers(0, 1));
    const int ship = g.add(2, 4000);
    auto& o = g.at(ship);
    o.at = {0, 100000000, 0};
    o.spin = {0, 0, 2000000};
    o.drift = {1000, 0, 0};
    const auto c0 = g.w.shape_of_body(ship).centre_of_mass;
    ASSERT_TRUE(g.w.lose_part(ship, 1));
    const auto c1 = g.w.shape_of_body(ship).centre_of_mass;
    // The centre moved 50 units along x; a yaw of 2e6 units a frame (0.0029 radian) carries a point
    // 50 units (12800 fine) to the side of the centre along y by about 37 fine units a frame.
    const double arm = double(c1.x - c0.x);
    const double expect = arm * 2000000.0 / 683565276.0;
    EXPECT_EQ(o.drift.x, 1000);
    EXPECT_NEAR(std::abs(o.drift.y), std::abs(expect), 1.5);
    EXPECT_NE(o.drift.y, 0);
}

TEST(wide_manifold,
     two_boxes_lying_face_to_face_touch_at_the_middle_and_the_corners_of_their_patch) {
    rig r;
    const auto ground = wide::shape_of(r.boxes.boxes_for(0x100, 2), 1);
    const auto cube = wide::shape_of(r.boxes.boxes_for(0x103, 2), 1);
    // The cube's bottom 20 fine units into the slab's top, 80 units off the slab's middle.
    const wide::pose pg{{0, 0, 0}, wide::identity()};
    const wide::pose pc{{80 * 256, 0, 100 * 256 + 50 * 256 - 20}, wide::identity()};
    const auto o = wide::touch(cube, pc, ground, pg);
    ASSERT_TRUE(o.hit);
    const auto m = wide::contact_manifold(cube, pc, ground, pg, o, 5);
    ASSERT_EQ(m.count, 5);
    EXPECT_EQ(m.points[0], o.point);
    // The middle of the patch, then the four corners of the cube's face, each at the contact's
    // height (halfway between the two faces).
    int corners = 0;
    for (int i = 1; i < 5; ++i) {
        const auto& p = m.points[static_cast<std::size_t>(i)];
        corners += std::abs(std::abs(p.x - 80 * 256) - 50 * 256) <= 2 &&
                   std::abs(std::abs(p.y) - 50 * 256) <= 2;
        EXPECT_NEAR(p.z, 100 * 256 - 10, 24);
    }
    EXPECT_EQ(corners, 4);
    // Fewer asked for, fewer given; one asked for, the deepest point alone.
    EXPECT_EQ(wide::contact_manifold(cube, pc, ground, pg, o, 2).count, 2);
    EXPECT_EQ(wide::contact_manifold(cube, pc, ground, pg, o, 1).count, 1);
    // The same set of corners whichever body is first.
    const auto swapped = wide::touch(ground, pg, cube, pc);
    const auto n = wide::contact_manifold(ground, pg, cube, pc, swapped, 5);
    ASSERT_EQ(n.count, 5);
    for (int i = 0; i < 5; ++i) {
        bool found = false;
        for (int j = 0; j < 5; ++j)
            found = found || (std::abs(n.points[static_cast<std::size_t>(i)].x -
                                       m.points[static_cast<std::size_t>(j)].x) <= 4 &&
                              std::abs(n.points[static_cast<std::size_t>(i)].y -
                                       m.points[static_cast<std::size_t>(j)].y) <= 4);
        EXPECT_TRUE(found) << i;
    }
}

TEST(wide_manifold, a_corner_into_a_face_gives_a_manifold_of_one_or_two_points) {
    rig r;
    const auto ground = wide::shape_of(r.boxes.boxes_for(0x100, 2), 1);
    const auto cube = wide::shape_of(r.boxes.boxes_for(0x103, 2), 1);
    const wide::pose pg{{0, 0, 0}, wide::identity()};
    // A cube turned onto its corner (45 degrees about x, then about y): its lowest corner is in.
    const wide::mat tilted =
        wide::orthonormal(wide::turned(wide::identity(), 0, 0x20000000, 0x20000000));
    const wide::pose pc{{0, 0, 100 * 256 + 85 * 256 - 100}, tilted};
    const auto o = wide::touch(cube, pc, ground, pg);
    ASSERT_TRUE(o.hit);
    EXPECT_LE(wide::contact_manifold(cube, pc, ground, pg, o, 5).count, 2);
}

TEST(wide_manifold, the_patch_point_is_the_centre_of_mass_over_the_patch_and_the_edge_past_it) {
    rig r;
    const auto ground = wide::shape_of(r.boxes.boxes_for(0x100, 2), 1);
    const auto cube = wide::shape_of(r.boxes.boxes_for(0x103, 2), 1);
    const wide::pose pg{{0, 0, 0}, wide::identity()};
    const wide::pose pc{{0, 0, 100 * 256 + 50 * 256 - 20}, wide::identity()};
    const auto o = wide::touch(cube, pc, ground, pg);
    const auto m = wide::contact_manifold(cube, pc, ground, pg, o, 5);
    // Over the patch: the point is below the target (the plane of the patch, the same x and y).
    const wide::vec over{20 * 256, -10 * 256, 150 * 256};
    const auto inside = wide::patch_point(m, o.normal, over);
    EXPECT_NEAR(inside.x, over.x, 3);
    EXPECT_NEAR(inside.y, over.y, 3);
    EXPECT_NEAR(inside.z, m.points[0].z, 3);
    // Past the cube's edge (the patch is the cube's face, 50 units each way): the nearest edge.
    const wide::vec past{80 * 256, 10 * 256, 150 * 256};
    const auto edge = wide::patch_point(m, o.normal, past);
    EXPECT_NEAR(edge.x, 50 * 256, 3);
    EXPECT_NEAR(edge.y, 10 * 256, 3);
    // A manifold of one gives its point.
    const auto one = wide::contact_manifold(cube, pc, ground, pg, o, 1);
    EXPECT_EQ(wide::patch_point(one, o.normal, past), o.point);
}

TEST(wide_manifold, a_plank_with_a_heavy_end_rests_on_a_slab_where_one_point_would_tip_it) {
    std::int64_t tipped = 0, still = 0;
    for (const int points : {1, 5}) {
        arena g(numbers(points, 1));
        const int ground = g.add(0, 65535);
        const int plank = g.add(1, 512);
        // On the slab (its top is 100 units up; the plank is 100 thick, the middle 50 up), its
        // centre of mass (75636 fine units along y) over the slab's middle.
        g.at(plank).at = {0, -75636, (100 + 50) * 256 - 40};
        std::int64_t worst = 0;
        for (int f = 0; f < 200; ++f) {
            // A steady press toward the slab, as thrust would give.
            g.at(plank).drift.z = -300;
            g.frame();
            worst = std::max(worst, spin_size(g.at(plank)));
        }
        (points == 1 ? tipped : still) = worst;
        (void)ground;
    }
    // One point turns it at once and tips it over (a spin of millions of units a frame); with the
    // patch it does not turn at all.
    EXPECT_GT(tipped, 1000000);
    EXPECT_EQ(still, 0);
}

TEST(wide_manifold,
     a_plank_whose_centre_of_mass_is_past_the_slabs_edge_tips_with_the_patch_as_well) {
    arena g(numbers(5, 1));
    g.add(0, 65535);
    const int plank = g.add(1, 512);
    // The slab ends at 16000 units: the plank's centre of mass (295 units along its y) is out.
    g.at(plank).at = {(16000 + 100) * 256, 0, (100 + 50) * 256 - 40};
    std::int64_t worst = 0;
    for (int f = 0; f < 100; ++f) {
        g.at(plank).drift.z = -300;
        g.frame();
        worst = std::max(worst, spin_size(g.at(plank)));
    }
    // (It hangs over the edge in x: the spin is about y.)
    EXPECT_GT(worst, 100000);
}

TEST(wide_manifold, a_hit_off_the_centre_turns_the_body_the_right_way_with_either) {
    for (const int points : {1, 5}) {
        arena g(numbers(points, 0));
        const int a = g.add(3, 512);
        const int b = g.add(3, 512);
        // `a` comes along +x at the upper part of `b`'s face: b is pushed along +x above its
        // middle, so it turns about y the right-handed way (spin.y positive).
        g.at(a).at = {-95 * 256, 0, 70 * 256};
        g.at(a).drift = {3000, 0, 0};
        for (int f = 0; f < 4; ++f)
            g.frame();
        EXPECT_GT(g.at(b).spin.y, 0) << points;
        EXPECT_LT(std::abs(g.at(b).spin.x), 1000) << points;
        EXPECT_GT(g.at(b).drift.x, 0) << points;
    }
}

namespace {

/// The energy of a body (mass times the squared speed, and the radii of gyration times the
/// squared spin about each axis), in doubles, whole halves left out.
double energy_of(arena& g, int i) {
    const auto& o = g.at(i);
    const auto& s = g.w.shape_of_body(i);
    const double m = g.w.mass_of(i);
    const double v2 = double(o.drift.x) * o.drift.x + double(o.drift.y) * o.drift.y +
                      double(o.drift.z) * o.drift.z;
    const double rad = 1.0 / 683565276.0;
    return m * v2 + m *
                        (double(s.gyration2.x) * o.spin.x * o.spin.x +
                         double(s.gyration2.y) * o.spin.y * o.spin.y +
                         double(s.gyration2.z) * o.spin.z * o.spin.z) *
                        rad * rad;
}

} // namespace

TEST(wide_manifold, a_bump_at_several_points_makes_no_energy_and_a_run_is_the_same_twice) {
    for (const int points : {1, 5}) {
        arena g(numbers(points, 1));
        const int a = g.add(1, 512);
        const int b = g.add(1, 900);
        g.at(a).at = {0, 0, 0};
        g.at(b).at = {40 * 256, 30 * 256, 100 * 256};
        g.at(b).drift = {-300, -200, -2500};
        g.at(a).drift = {100, 0, 800};
        g.at(b).spin = {20000, 30000, 10000};
        const double before = energy_of(g, a) + energy_of(g, b);
        for (int f = 0; f < 40; ++f)
            g.frame();
        EXPECT_LE(energy_of(g, a) + energy_of(g, b), before * 1.0001) << points;
    }
    const auto run = [](int points) {
        arena g(numbers(points, 1));
        g.add(0, 65535);
        const int plank = g.add(1, 512);
        g.at(plank).at = {200 * 256, 100 * 256, (100 + 50) * 256 - 40};
        g.at(plank).drift = {500, 0, -2000};
        g.at(plank).spin = {0, 30000, 20000};
        for (int f = 0; f < 300; ++f)
            g.frame();
        return g.w.hash();
    };
    EXPECT_EQ(run(5), run(5));
    EXPECT_NE(run(5), run(1));
}
