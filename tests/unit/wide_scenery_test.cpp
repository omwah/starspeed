// Scenery in the wide world: a world, a sun or a ring is a body of the fight's own space with a
// place and a size, solid to ships and craft as a sphere they slide along, and nothing else: no
// hit points, never a target or something the ships' thinking sees, not struck by shots, not
// removed when the fight ends. A pack that allows none has the fight it had.
#include "games/common/combat/wide/wide_math.h"
#include "games/common/combat/wide/wide_world.h"

#include <algorithm>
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

/// What a fight is made of: no boxes and no tables beyond what a lone ship in empty space needs.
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

/// The numbers of a fight with thrust and room for `bodies` of scenery.
fight_world numbers_with(int bodies) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.thrust_accel = 96;
    n.scenery_bodies = bodies;
    return n;
}

/// A world with the player at the origin facing +y with `top` its top speed.
struct sortie {
    rig r;
    wide::wide_world w;
    sortie(const fight_world& n, int top) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].at = {0, 0, 0};
        w.bodies[0].top_speed = top;
    }
    /// A sphere of scenery `radius` units across its middle, `ahead` units ahead of the origin and
    /// `across` to the right.
    int sphere(int radius, int ahead, int across = 0, bool solid = true) {
        wide::scenery_spec spec;
        spec.at = {across * 256, ahead * 256, 0};
        spec.radius = radius;
        spec.model = 4;
        spec.solid = solid;
        return w.add_scenery(spec);
    }
    void frame(int throttle) {
        w.player_throttle = throttle;
        frame_input in;
        w.step(in, nullptr);
    }
    /// The distance from the player's middle to the middle of body `index`, in fine units.
    std::int64_t gap_to(int index) const {
        const auto& a = w.bodies[0].at;
        const auto& b = w.bodies[static_cast<std::size_t>(index)].at;
        return wide::length(
            {std::int64_t{a.x} - b.x, std::int64_t{a.y} - b.y, std::int64_t{a.z} - b.z});
    }
    /// How fast the player's ship goes, in fine units a frame.
    std::int64_t pace() const {
        const auto v = w.velocity_of(w.bodies[0]);
        return wide::length({v.x, v.y, v.z});
    }
    /// A ship of the enemy's at `at` (units).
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
};

} // namespace

TEST(wide_scenery, a_pack_that_allows_none_has_the_fight_it_had) {
    EXPECT_EQ(fight_world{}.scenery_bodies, 0);
    sortie with(numbers_with(0), 100), without(numbers_with(0), 100);
    EXPECT_EQ(with.sphere(500, 3000), -1);
    EXPECT_EQ(with.w.scenery_count(), 0);
    for (int f = 0; f < 20; ++f)
        with.frame(60), without.frame(60);
    EXPECT_EQ(with.w.hash(), without.w.hash());
}

TEST(wide_scenery, a_set_that_is_taken_out_leaves_the_fight_as_if_none_had_been_placed) {
    sortie placed(numbers_with(3), 100), none(numbers_with(3), 100);
    ASSERT_GE(placed.sphere(500, 3000), 0);
    ASSERT_GE(placed.sphere(300, 6000), 0);
    EXPECT_EQ(placed.w.scenery_count(), 2);
    placed.w.clear_scenery();
    EXPECT_EQ(placed.w.scenery_count(), 0);
    EXPECT_EQ(placed.w.hash(), none.w.hash());
    // (The ship is not kept out of a sphere that is gone, and the places are free again.)
    for (int f = 0; f < 40; ++f)
        placed.frame(100), none.frame(100);
    EXPECT_EQ(placed.w.hash(), none.w.hash());
    EXPECT_GE(placed.sphere(500, 3000), 0);
}

TEST(wide_scenery, only_the_place_and_size_of_a_body_are_in_the_hash_not_its_facing) {
    sortie a(numbers_with(2), 100), b(numbers_with(2), 100);
    wide::scenery_spec spec;
    spec.at = {256 * 3000, 256 * 4000, 0};
    spec.radius = 500;
    spec.model = 4;
    ASSERT_GE(a.w.add_scenery(spec), 0);
    // (The same body, its attitude off by what another machine's rounding might make it.)
    spec.facing[0] += 3, spec.facing[4] -= 2;
    ASSERT_GE(b.w.add_scenery(spec), 0);
    EXPECT_EQ(a.w.hash(), b.w.hash());
    spec.at.x += 1;
    sortie c(numbers_with(2), 100);
    ASSERT_GE(c.w.add_scenery(spec), 0);
    EXPECT_NE(a.w.hash(), c.w.hash());
}

TEST(wide_scenery, the_world_hash_gains_words_only_while_bodies_exist) {
    sortie none(numbers_with(2), 100), one(numbers_with(2), 100);
    const auto before = one.w.hash();
    EXPECT_EQ(before, none.w.hash());
    ASSERT_EQ(one.sphere(500, 3000), 2);
    EXPECT_NE(one.w.hash(), before);
    EXPECT_EQ(one.w.scenery_count(), 1);
    // (The same bodies give the same hash.)
    sortie other(numbers_with(2), 100);
    other.sphere(500, 3000);
    EXPECT_EQ(other.w.hash(), one.w.hash());
}

TEST(wide_scenery, a_body_is_a_category_of_its_own_and_the_table_takes_what_the_pack_allows) {
    sortie s(numbers_with(2), 100);
    const int a = s.sphere(500, 3000), b = s.sphere(900, 9000, 100);
    ASSERT_GE(a, 2);
    ASSERT_GT(b, a);
    EXPECT_EQ(s.w.bodies[static_cast<std::size_t>(a)].category, 8);
    EXPECT_EQ(s.w.bodies[static_cast<std::size_t>(a)].state(), 8);
    EXPECT_EQ(s.w.bodies[static_cast<std::size_t>(a)].radius, 500);
    EXPECT_EQ(s.sphere(100, 1000), -1) << "(the pack allows two)";
    // (A size of nothing, or beyond what a keep-out sphere can be, is refused.)
    sortie t(numbers_with(4), 100);
    EXPECT_EQ(t.sphere(0, 1000), -1);
    EXPECT_EQ(t.sphere(8388608, 1000), -1);
    EXPECT_GE(t.sphere(8388607, 1000), 0);
    wide::scenery_spec far;
    far.radius = 10;
    far.at = {2'000'000'000, 0, 0};
    EXPECT_EQ(t.w.add_scenery(far), -1) << "(beyond the world's edge)";
}

TEST(wide_scenery, it_is_never_a_target_never_in_the_sights_and_never_removed) {
    sortie s(numbers_with(1), 100);
    const int body = s.sphere(500, 3000);
    ASSERT_GE(body, 2);
    const fight_traits traits;
    EXPECT_EQ(s.w.next_target(-1, traits, 2), -1);
    EXPECT_EQ(s.w.in_sight(0).reach, world::sighting{}.reach)
        << "(it is dead ahead and not in the sights)";
    s.w.remove(body);
    EXPECT_EQ(s.w.bodies[static_cast<std::size_t>(body)].category, 8);
    // (Nor when the fight ends: the surrender removes what is not the player's.)
    s.w.demand_count = 3;
    (void)s.w.surrender();
    EXPECT_EQ(s.w.bodies[static_cast<std::size_t>(body)].category, 8);
    EXPECT_EQ(s.w.scenery_count(), 1);
}

TEST(wide_scenery, a_shot_passes_through_it_untouched) {
    sortie s(numbers_with(1), 100);
    const int body = s.sphere(300, 400);
    ASSERT_GE(body, 2);
    const int shot = s.w.fire_bolt(0, 0, 3000, 50, 40);
    ASSERT_GE(shot, 0);
    std::int32_t farthest = 0;
    for (int f = 0; f < 40 && s.w.bodies[static_cast<std::size_t>(shot)].state() != 0; ++f) {
        s.frame(0);
        farthest = std::max(farthest, s.w.bodies[static_cast<std::size_t>(shot)].at.y);
        EXPECT_EQ(s.w.bodies[static_cast<std::size_t>(body)].damage_taken, 0);
        EXPECT_EQ(s.w.bodies[static_cast<std::size_t>(body)].category, 8);
    }
    EXPECT_GT(farthest, 700 * 256) << "(the shot went on past the far side of the sphere)";
}

TEST(wide_scenery, the_tug_flown_at_it_at_its_top_speed_stops_at_the_surface_and_is_never_inside) {
    // A world of 5000 units 20000 ahead; the tug at its top speed with the engines at full.
    sortie s(numbers_with(1), 72);
    const int body = s.sphere(5000, 20000);
    ASSERT_GE(body, 2);
    // (The sphere and the tug's own reach: the tug's shape is a cube of its radius here.)
    const std::int64_t least = std::int64_t{5000} * 256 + s.w.shape_of_body(0).bound;
    std::int64_t nearest = std::int64_t{1} << 40;
    for (int f = 0; f < 2500; ++f) {
        s.frame(72);
        nearest = std::min(nearest, s.gap_to(body));
        ASSERT_GE(s.gap_to(body), least) << "inside the sphere at frame " << f;
    }
    // It came to the surface (within a few units of it, the hull's own reach counted) and rests
    // there.
    EXPECT_LT(nearest - least, 4 * 256);
    EXPECT_LT(s.pace(), 2000) << "(its velocity toward the sphere is gone)";
}

TEST(wide_scenery, a_craft_that_comes_in_at_a_slant_slides_along_the_surface) {
    sortie s(numbers_with(1), 72);
    const int body = s.sphere(2000, 4000, 1200);
    ASSERT_GE(body, 2);
    std::int32_t along_most = 0;
    const std::int64_t least = std::int64_t{2000} * 256 + s.w.shape_of_body(0).bound;
    for (int f = 0; f < 2500; ++f) {
        s.frame(72);
        ASSERT_GE(s.gap_to(body), least);
        along_most = std::max(along_most, s.w.bodies[0].at.y);
    }
    // (It went past the sphere's middle on the way: not stopped dead at the first touch.)
    EXPECT_GT(along_most, 4000 * 256);
}

TEST(wide_scenery, no_speed_carries_a_body_through_it_and_a_body_inside_it_is_put_out) {
    // A speed far past any ship's (a frame of 25,000 units), straight at a sphere of 5000.
    sortie fast(numbers_with(1), 100);
    const int body = fast.sphere(5000, 40000);
    ASSERT_GE(body, 2);
    fast.w.bodies[0].speed = 25000 * 8;
    for (int f = 0; f < 6; ++f) {
        frame_input in;
        fast.w.step(in, nullptr);
        ASSERT_GE(fast.gap_to(body), std::int64_t{5000} * 256) << f;
    }
    // A ship put in the middle of it comes out on the surface, along some line from the middle;
    // so does one put just inside the skin.
    sortie s(numbers_with(1), 100);
    const int world = s.sphere(1000, 5000);
    const int inside = s.ship(0, 5000, 0), skin = s.ship(0, 5000 + 995, 0);
    frame_input in;
    s.w.step(in, nullptr);
    for (const int i : {inside, skin}) {
        const auto& o = s.w.bodies[static_cast<std::size_t>(i)];
        const auto& m = s.w.bodies[static_cast<std::size_t>(world)];
        const auto d = wide::length({std::int64_t{o.at.x} - m.at.x, std::int64_t{o.at.y} - m.at.y,
                                     std::int64_t{o.at.z} - m.at.z});
        EXPECT_GE(d, std::int64_t{1000} * 256) << i;
        EXPECT_LT(d, std::int64_t{1000 + 80} * 256) << i;
    }
}

TEST(wide_scenery, a_ship_that_is_not_the_players_is_kept_out_too_and_a_part_is_not_a_body) {
    sortie s(numbers_with(1), 100);
    const int world = s.sphere(1000, 5000);
    const int ship = s.ship(0, 4000, 0);
    s.w.bodies[static_cast<std::size_t>(ship)].speed = 50;
    s.w.bodies[static_cast<std::size_t>(ship)].top_speed = 50;
    for (int f = 0; f < 400; ++f) {
        s.frame(0);
        const auto& o = s.w.bodies[static_cast<std::size_t>(ship)];
        const auto& m = s.w.bodies[static_cast<std::size_t>(world)];
        ASSERT_GE(wide::length({std::int64_t{o.at.x} - m.at.x, std::int64_t{o.at.y} - m.at.y,
                                std::int64_t{o.at.z} - m.at.z}),
                  std::int64_t{1000} * 256)
            << f;
    }
    // A sphere that is not solid keeps nothing out.
    sortie ghost(numbers_with(1), 100);
    const int air = ghost.sphere(1000, 5000, 0, false);
    ASSERT_GE(air, 2);
    const int through = ghost.ship(0, 5000, 0);
    frame_input in;
    ghost.w.step(in, nullptr);
    EXPECT_EQ(ghost.w.bodies[static_cast<std::size_t>(through)].at.y, 5000 * 256);
}

TEST(wide_scenery, it_turns_by_its_own_spin_and_stays_a_rotation) {
    sortie s(numbers_with(2), 100);
    wide::scenery_spec spec;
    spec.at = {0, 20000 * 256, 0};
    spec.radius = 500;
    spec.turn = 1u << 24; // (a 256th of a turn a frame)
    const int turning = s.w.add_scenery(spec);
    spec.turn = 0;
    const int still = s.w.add_scenery(spec);
    ASSERT_GE(turning, 2);
    ASSERT_GT(still, turning);
    const auto start = s.w.bodies[static_cast<std::size_t>(turning)].facing;
    for (int f = 0; f < 64; ++f)
        s.frame(0);
    // A quarter of a turn about the up axis: the right axis has become the ahead axis.
    const auto& m = s.w.bodies[static_cast<std::size_t>(turning)].facing;
    EXPECT_NEAR(m[0], 0, 1 << 14);
    EXPECT_NEAR(m[3], -wide::one, 1 << 14); // (a turn to the right)
    EXPECT_EQ(m[2], start[2]);              // (its up is where it was)
    EXPECT_EQ(m[5], start[5]);
    EXPECT_EQ(s.w.bodies[static_cast<std::size_t>(still)].facing, wide::identity());
    for (int f = 0; f < 5000; ++f)
        s.frame(0);
    const auto& n = s.w.bodies[static_cast<std::size_t>(turning)].facing;
    // (Still a rotation after five thousand turns: unit columns.)
    for (int col = 0; col < 3; ++col) {
        const std::int64_t len =
            wide::length({n[static_cast<std::size_t>(col)], n[static_cast<std::size_t>(3 + col)],
                          n[static_cast<std::size_t>(6 + col)]});
        EXPECT_NEAR(static_cast<double>(len), static_cast<double>(wide::one), 4096.0);
    }
}
