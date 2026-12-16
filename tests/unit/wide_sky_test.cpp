// The sky of the wide world: bodies kept outside the integer space of the fight (a world as large as
// a world, a sun as large as a sun, a hundred million units off), which pull ships by the same law
// as the scenery does, from where they truly are, are not solid, and are only seen by direction and
// size. A pack that allows none has the fight it had.
#include "games/common/combat/wide/wide_math.h"
#include "games/common/combat/wide/wide_world.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

struct rig {
    weapon_stats weapons{std::vector<std::uint8_t>{0x90, 0x01, 100, 0, 0, 0, 0, 0, 2, 0, 0, 1, 0, 0,
                                                   100, 100, 200, 0}};
    hit_boxes boxes{hit_boxes::lists{}};
    core::msc_lcg rng{1};
    environment env;
    rig() : env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}} {
        env.shape.objects = 64;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

fight_world numbers_with(int constant, int skies, int scenery = 4) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.scenery_bodies = scenery;
    n.sky_bodies = skies;
    n.gravity_constant = constant;
    return n;
}

struct scene {
    rig r;
    wide::wide_world w;
    explicit scene(const fight_world& n) : w(r.env, n) { wide::spawn_player(w); }
    int sky(std::int64_t x, std::int64_t y, std::int64_t z, std::int64_t radius, std::uint64_t mass,
            int shift = 0) {
        wide::sky_spec spec;
        spec.at = {x, y, z};
        spec.radius = radius;
        spec.mass = mass;
        spec.mass_shift = shift;
        spec.model = 4;
        return w.add_sky(spec);
    }
    int scenery(int x, int y, int z, int radius, std::int32_t mass, bool solid = false) {
        wide::scenery_spec spec;
        spec.at = {x * 256, y * 256, z * 256};
        spec.radius = radius;
        spec.model = 4;
        spec.solid = solid;
        spec.mass = mass;
        return w.add_scenery(spec);
    }
    int ship(int x, int y, int z) {
        const int n = w.allocate();
        auto& o = w.bodies[static_cast<std::size_t>(n)];
        o.set_state(0x205);
        o.model = 1;
        o.radius = 20;
        o.at = o.previous = {x * 256, y * 256, z * 256};
        o.hull = 10;
        return n;
    }
    void frames(int n) {
        for (int f = 0; f < n; ++f) {
            frame_input in;
            w.step(in, nullptr);
        }
    }
    wide::body& at(int i) { return w.bodies[static_cast<std::size_t>(i)]; }
};

std::int64_t exact(const wide::body& o, int axis) {
    const std::int32_t whole = axis == 0 ? o.drift.x : axis == 1 ? o.drift.y : o.drift.z;
    const std::int32_t part =
        axis == 0 ? o.drift_frac.x : axis == 1 ? o.drift_frac.y : o.drift_frac.z;
    return (static_cast<std::int64_t>(whole) << 16) + part;
}

} // namespace

TEST(wide_sky, a_pack_that_allows_none_has_the_fight_it_had) {
    EXPECT_EQ(fight_world{}.sky_bodies, 0);
    scene with(numbers_with(2, 0)), without(numbers_with(2, 0));
    EXPECT_EQ(with.sky(0, 5000, 0, 100, 1000), -1);
    EXPECT_EQ(with.w.sky_count(), 0);
    for (auto* s : {&with, &without})
        s->at(s->ship(100, 0, 0)).drift = {5, 7, 0};
    with.frames(60), without.frames(60);
    EXPECT_EQ(with.w.hash(), without.w.hash());
}

TEST(wide_sky, a_body_is_refused_that_the_space_of_the_sky_cannot_hold) {
    scene s(numbers_with(2, 2));
    EXPECT_GE(s.sky(0, 5000, 0, 100, 1000), 0);
    EXPECT_GE(s.sky(0, -5000, 0, 100, 1000), 0);
    EXPECT_EQ(s.sky(5000, 0, 0, 100, 1000), -1) << "(the third of two)";
    s.w.clear_sky();
    EXPECT_EQ(s.w.sky_count(), 0);
    EXPECT_EQ(s.sky(0, 5000, 0, 0, 1000), -1) << "(no size)";
    EXPECT_EQ(s.sky(0, 5000, 0, (std::int64_t{1} << 40) + 1, 1000), -1);
    EXPECT_EQ(s.sky((std::int64_t{1} << 40) + 1, 0, 0, 100, 1000), -1);
    EXPECT_EQ(s.sky(0, 5000, 0, 100, (std::uint64_t{1} << 48) + 1), -1);
    EXPECT_EQ(s.sky(0, 5000, 0, 100, 1000, 25), -1);
    EXPECT_EQ(s.sky(0, 5000, 0, 100, 1000, -1), -1);
    EXPECT_GE(s.sky(0, 5000, 0, 100, std::uint64_t{1} << 48, 24), 0);
}

TEST(wide_sky, a_sky_body_pulls_as_scenery_of_the_same_mass_in_the_same_place_does) {
    scene sky_body(numbers_with(2, 1)), scenery(numbers_with(2, 1));
    sky_body.sky(3000, 40000, -2000, 5000, 12000000);
    scenery.scenery(3000, 40000, -2000, 5000, 12000000);
    const int a = sky_body.ship(100, 0, 0), b = scenery.ship(100, 0, 0);
    sky_body.frames(200), scenery.frames(200);
    for (int axis = 0; axis < 3; ++axis)
        EXPECT_EQ(exact(sky_body.at(a), axis), exact(scenery.at(b), axis)) << axis;
    EXPECT_NE(exact(sky_body.at(a), 1), 0);
    // (The shift is a factor of two a step.)
    scene shifted(numbers_with(2, 1)), plain(numbers_with(2, 1));
    shifted.sky(3000, 40000, -2000, 5000, 1500000, 3);
    plain.sky(3000, 40000, -2000, 5000, 12000000);
    const int c = shifted.ship(100, 0, 0), d = plain.ship(100, 0, 0);
    shifted.frames(50), plain.frames(50);
    for (int axis = 0; axis < 3; ++axis)
        EXPECT_EQ(exact(shifted.at(c), axis), exact(plain.at(d), axis)) << axis;
}

TEST(wide_sky, a_world_a_hundred_million_units_off_pulls_from_where_it_truly_is) {
    // A world 765,000,000 units off with the mass that makes its pull at the ship equal to that of
    // a body 25,000 units off of 12,000,000: the mass over the square of the distance is the same
    // (the distance is 30,600 times as great, the mass 30,600^2 = 936,360,000 times).
    scene far(numbers_with(2, 1)), near(numbers_with(2, 1));
    far.sky(0, 765000000, 0, 153000000, 685810546875ull, 14);
    near.scenery(0, 25000, 0, 5000, 12000000);
    const int a = far.ship(0, 0, 0), b = near.ship(0, 0, 0);
    far.frames(100), near.frames(100);
    const double pulled_far = static_cast<double>(exact(far.at(a), 1));
    const double pulled_near = static_cast<double>(exact(near.at(b), 1));
    ASSERT_GT(pulled_near, 0);
    EXPECT_NEAR(pulled_far / pulled_near, 1.0, 0.01);
    EXPECT_EQ(exact(far.at(a), 0), 0);
    EXPECT_EQ(exact(far.at(a), 2), 0);
    // A sun as far as the sky can say: 225 billion units, its mass 1.0125e20 = 96,559,524,536,133
    // times 2^20 (the same pull as a body of 2,000,000,000 at 1,000,000 units).
    scene sun(numbers_with(2, 1)), sun_near(numbers_with(2, 1));
    sun.sky(0, 225000000000ll, 0, 15300000000ll, 96559524536133ull, 20);
    sun_near.scenery(0, 1000000, 0, 68000, 2000000000);
    const int c = sun.ship(0, 0, 0), d = sun_near.ship(0, 0, 0);
    sun.frames(100), sun_near.frames(100);
    // (A pull of about 70 sub units a frame, each frame floored: two or three percent apart.)
    EXPECT_NEAR(static_cast<double>(exact(sun.at(c), 1)) /
                    static_cast<double>(exact(sun_near.at(d), 1)),
                1.0, 0.03);
}

TEST(wide_sky, the_pull_changes_by_the_ships_place_in_the_fight_only_by_its_share_of_the_distance) {
    scene s(numbers_with(2, 1));
    s.sky(0, 765000000, 0, 153000000, 685810546875ull, 14);
    const int near = s.ship(500, 0, 0), toward = s.ship(500, 3500000, 0);
    s.frames(10);
    // (3.5 million units nearer, 0.46 percent nearer: the pull is 0.9 percent stronger; the fight's own space reaches 4 million units.)
    const double ratio =
        static_cast<double>(exact(s.at(toward), 1)) / static_cast<double>(exact(s.at(near), 1));
    EXPECT_NEAR(ratio, 1.0 / ((1 - 3.5 / 765.0) * (1 - 3.5 / 765.0)), 0.002);
}

TEST(wide_sky, a_sky_body_is_not_solid_and_a_ship_may_fly_through_its_place) {
    scene s(numbers_with(0, 1)), solid(numbers_with(0, 1));
    s.sky(0, 0, 0, 500, 0);
    solid.scenery(0, 0, 0, 500, 0, true);
    s.frames(20), solid.frames(20);
    EXPECT_EQ(s.at(0).at, (wide::vec{0, 0, 0})) << "(the player's ship stays where it is)";
    EXPECT_NE(solid.at(0).at, (wide::vec{0, 0, 0})) << "(a solid body pushes it out)";
    // It is no body of the table, a target or a radar contact.
    EXPECT_EQ(s.w.count, 2);
}

TEST(wide_sky, what_the_eye_sees_of_a_body_is_its_offset_in_fine_units_and_its_length) {
    scene s(numbers_with(0, 1));
    const int sun = s.sky(300000000, 400000000, 0, 15000, 0);
    ASSERT_EQ(sun, 0);
    const auto from_origin = s.w.sky_from_eye(0, 0);
    EXPECT_EQ(from_origin.offset.x, std::int64_t{300000000} * 256);
    EXPECT_EQ(from_origin.offset.y, std::int64_t{400000000} * 256);
    EXPECT_EQ(from_origin.offset.z, 0);
    EXPECT_EQ(from_origin.length, std::int64_t{500000000} * 256);
    // (The ship 1000 units off: the offset follows, to the fine unit.)
    s.at(0).at = {256 * 1000, 256 * -2000, 256 * 30};
    const auto moved = s.w.sky_from_eye(0, 0);
    EXPECT_EQ(moved.offset.x, std::int64_t{300000000 - 1000} * 256);
    EXPECT_EQ(moved.offset.y, std::int64_t{400000000 + 2000} * 256);
    EXPECT_EQ(moved.offset.z, std::int64_t{-30} * 256);
}

TEST(wide_sky, a_body_of_the_sky_is_in_the_hash_by_its_place_size_and_weight_not_its_facing) {
    scene a(numbers_with(0, 1)), b(numbers_with(0, 1)), none(numbers_with(0, 1));
    wide::sky_spec spec;
    spec.at = {1000000, 2000000, 3000000};
    spec.radius = 5000;
    spec.mass = 7;
    spec.model = 4;
    ASSERT_GE(a.w.add_sky(spec), 0);
    spec.facing[0] += 3, spec.facing[4] -= 2;
    ASSERT_GE(b.w.add_sky(spec), 0);
    EXPECT_EQ(a.w.hash(), b.w.hash());
    EXPECT_NE(a.w.hash(), none.w.hash());
    spec.mass = 8;
    scene c(numbers_with(0, 1));
    ASSERT_GE(c.w.add_sky(spec), 0);
    EXPECT_NE(a.w.hash(), c.w.hash());
    a.w.clear_sky();
    EXPECT_EQ(a.w.hash(), none.w.hash());
}
