// The wide world's turret: a part that looks for the player's missiles and craft in its reach and
// cone and wears one down at a time, as the flat world's turret does, with the numbers of its own
// fields; off (the pack gives no `turret_damage`) it does nothing and the fight is as it was.
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/wide_world.h"

#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

constexpr std::int32_t unit = 256;

hit_box box_of(int x, int y, int z, int dx, int dy, int dz) {
    hit_box b;
    b.x = static_cast<std::int16_t>(x), b.y = static_cast<std::int16_t>(y),
    b.z = static_cast<std::int16_t>(z);
    b.dx = static_cast<std::int16_t>(dx), b.dy = static_cast<std::int16_t>(dy),
    b.dz = static_cast<std::int16_t>(dz);
    return b;
}

/// The player's models of the test: 0 a small craft, 1 the tug, 2 a missile.
hit_boxes::lists lists_for_the_test() {
    hit_boxes::lists lists;
    lists.player.push_back({box_of(-16, -33, -16, 32, 66, 32)});
    lists.player.push_back({box_of(-215, -439, -68, 430, 973, 219)});
    lists.player.push_back({box_of(-10, -29, -10, 20, 58, 20)});
    lists.species.assign(3, {});
    return lists;
}

struct rig {
    hit_boxes boxes{lists_for_the_test()};
    core::msc_lcg rng{7};
    environment env;
    rig() : env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, nullptr, false, {}, {}, {}} {
        env.shape.objects = 64;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

fight_world turret_numbers(int damage = 25) {
    fight_world n;
    n.turret_damage = damage;
    return n;
}

struct arena {
    rig r;
    wide::wide_world w;
    int destroyed = 0, sounds = 0;
    explicit arena(const fight_world& n) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].radius = 100;
        w.bodies[0].hull = 100;
    }
    wide::body& at(int i) { return w.bodies[static_cast<std::size_t>(i)]; }
    /// A turret (a part of the enemy side) at `where` (whole units) looking along +y, whose reach
    /// is `reach` units and whose cone is `cone` (a Q15 cosine).
    int turret(std::array<int, 3> where, int reach = 2000, int cone = 0) {
        const int n = w.allocate();
        auto& t = at(n);
        t.set_state(0x207);
        t.hull = 1, t.radius = 24;
        t.top_speed = reach / 16, t.turn_rate = cone;
        t.at = t.previous = {where[0] * unit, where[1] * unit, where[2] * unit};
        t.target = -1;
        return n;
    }
    /// One of the player's missiles (category 2) at `where`, with `hull`.
    int missile(std::array<int, 3> where, int hull = 100000, int category = 2) {
        const int n = w.allocate();
        auto& m = at(n);
        m.set_state(static_cast<std::uint16_t>(0x100 | category));
        m.hull = hull, m.radius = 10;
        m.at = m.previous = {where[0] * unit, where[1] * unit, where[2] * unit};
        m.target = -1;
        return n;
    }
    void tell() {
        for (const auto& e : w.events) {
            if (e.what == event::kind::ship_destroyed)
                ++destroyed;
            if (e.what == event::kind::sound && e.value == 4)
                ++sounds;
        }
        w.events.clear();
    }
    /// The turret thinks on beat `beat`.
    bool think(int t, int beat) {
        w.beat = static_cast<std::uint16_t>(beat);
        const bool engaged = w.turret_think(t);
        tell();
        return engaged;
    }
    /// How many of `frames` frames (on beats 0, 1, 2, ...) the turret engaged.
    int engagements(int t, int frames) {
        int count = 0;
        for (int f = 0; f < frames; ++f)
            count += think(t, f) ? 1 : 0;
        return count;
    }
};

} // namespace

TEST(wide_turret, with_no_number_in_the_pack_it_does_nothing_and_draws_nothing) {
    arena a(turret_numbers(0));
    const int t = a.turret({0, 0, 0});
    const int m = a.missile({0, 500, 0});
    core::msc_lcg same{7};
    for (int f = 0; f < 64; ++f)
        EXPECT_FALSE(a.think(t, f));
    EXPECT_EQ(a.at(m).damage_taken, 0);
    EXPECT_EQ(a.at(t).target, -1);
    EXPECT_EQ(a.r.rng.next15(), same.next15()) << "no draw of the random generator was made";
}

TEST(wide_turret, a_target_in_reach_and_in_front_is_taken_on_the_fourth_beat_and_worn_down) {
    arena a(turret_numbers());
    const int t = a.turret({0, 0, 0});
    const int m = a.missile({0, 500, 0});
    // A new target is looked for on every fourth beat only.
    for (int beat : {1, 2, 3, 5, 6, 7}) {
        EXPECT_FALSE(a.think(t, beat)) << beat;
        EXPECT_EQ(a.at(t).target, -1) << beat;
    }
    EXPECT_TRUE(a.think(t, 4));
    EXPECT_EQ(a.at(t).target, m);
    // From then on it works on that target on the beats that agree, by a draw, with whether the
    // beat is odd or even: the long run is about half of the beats.
    const int engaged = a.engagements(t, 400);
    EXPECT_GT(engaged, 120);
    EXPECT_LT(engaged, 280);
    EXPECT_EQ(a.at(t).target, m);
}

TEST(wide_turret, nothing_out_of_reach_or_behind_or_outside_the_cone_is_taken) {
    arena a(turret_numbers());
    const int t = a.turret({0, 0, 0}, 1008, 0);
    // The reach is 1008 plus the two radii (10 and 24): 1042.
    const int far = a.missile({0, 1050, 0});
    a.missile({0, -500, 0}); // behind
    EXPECT_EQ(a.engagements(t, 64), 0);
    EXPECT_EQ(a.at(t).target, -1);
    a.at(far).at = a.at(far).previous = {0, 1040 * unit, 0};
    EXPECT_TRUE(a.think(t, 0)) << "just inside the reach";
    EXPECT_EQ(a.at(t).target, far);

    // A narrow cone (a cosine of 0.8) refuses what is 60 degrees off its line of sight.
    arena b(turret_numbers());
    const int u = b.turret({0, 0, 0}, 2000, 26214);
    b.missile({866, 500, 0}); // 60 degrees to the right of the nose
    EXPECT_EQ(b.engagements(u, 64), 0);
    const int near = b.missile({300, 500, 0}); // 31 degrees
    EXPECT_TRUE(b.think(u, 0));
    EXPECT_EQ(b.at(u).target, near);

    // The cone turns with the part: turned a quarter turn to the right it sees the first one.
    arena c(turret_numbers());
    const int v = c.turret({0, 0, 0}, 2000, 26214);
    c.missile({866, 500, 0});
    c.at(v).set_angles(0x40000000u, 0, 0);
    EXPECT_TRUE(c.think(v, 0));
}

TEST(wide_turret, it_looks_for_the_players_missiles_and_craft_and_nothing_else) {
    arena a(turret_numbers());
    const int t = a.turret({0, 0, 0});
    const int shot = a.missile({0, 300, 0}, 100000, 1);  // a bolt
    const int enemy = a.missile({0, 300, 0}, 100000, 2); // an enemy's missile
    a.at(enemy).owner = 2;
    const int ship = a.missile({0, 300, 0}, 100000, 5);  // a ship
    const int dying = a.missile({0, 300, 0}, 100000, 2); // one being destroyed
    a.at(dying).owner |= 0x80;
    EXPECT_EQ(a.engagements(t, 64), 0);
    (void)shot, (void)ship;
    const int craft = a.missile({0, 300, 0}, 100000, 3);
    EXPECT_TRUE(a.think(t, 0));
    EXPECT_EQ(a.at(t).target, craft);
}

TEST(wide_turret, a_hit_lands_one_time_in_four_for_the_pack_damage_and_a_miss_does_none) {
    arena a(turret_numbers(25));
    const int t = a.turret({0, 0, 0});
    const int m = a.missile({0, 500, 0});
    ASSERT_TRUE(a.think(t, 0));
    const int before = a.at(m).damage_taken;
    int engaged = 0;
    for (int f = 0; f < 4000; ++f)
        engaged += a.think(t, f) ? 1 : 0;
    const int hits = (a.at(m).damage_taken - before) / 25;
    EXPECT_EQ((a.at(m).damage_taken - before) % 25, 0) << "each hit does the pack's damage";
    EXPECT_GT(hits, 0);
    EXPECT_LT(hits, engaged) << "some shots miss";
    // One in four of the turns it engages: about 500 of some 2000.
    EXPECT_GT(hits * 4, engaged * 3 / 4);
    EXPECT_LT(hits * 4, engaged * 5 / 4);
}

TEST(wide_turret, a_missile_is_gone_at_twice_its_hull_and_the_turret_looks_for_another) {
    arena a(turret_numbers(25));
    const int t = a.turret({0, 0, 0});
    const int m = a.missile({0, 500, 0}, 25); // two hits of 25 are twice the hull
    const int other = a.missile({0, 600, 0}, 100000);
    ASSERT_TRUE(a.think(t, 0));
    EXPECT_EQ(a.at(t).target, m);
    int beat = 1;
    while (a.at(m).state() != 0 && beat < 4000)
        a.think(t, beat++);
    EXPECT_EQ(a.at(m).state(), 0) << "the missile is gone";
    EXPECT_EQ(a.destroyed, 1);
    EXPECT_EQ(a.at(t).target, -1) << "the turret's mark is clear";
    EXPECT_GT(a.at(other).damage_taken, -1);
    EXPECT_EQ(a.at(other).damage_taken, 0) << "the other was not touched";
    while (a.at(t).target != other && beat < 4000)
        a.think(t, beat++);
    EXPECT_EQ(a.at(t).target, other);
}

TEST(wide_turret, a_target_that_has_left_the_reach_is_dropped) {
    arena a(turret_numbers());
    const int t = a.turret({0, 0, 0}, 1000);
    const int m = a.missile({0, 500, 0});
    ASSERT_TRUE(a.think(t, 0));
    a.at(m).at = a.at(m).previous = {0, 3000 * unit, 0};
    int beat = 1;
    while (a.at(t).target >= 0 && beat < 400)
        a.think(t, beat++);
    EXPECT_EQ(a.at(t).target, -1);
}

TEST(wide_turret, the_missile_the_pilot_flies_is_told_of_the_ray_with_a_sound) {
    arena a(turret_numbers());
    const int t = a.turret({0, 0, 0});
    const int m = a.missile({0, 500, 0});
    a.w.viewpoint = m;
    ASSERT_TRUE(a.think(t, 0));
    bool struck = false, seen = false;
    for (int f = 1; f < 400; ++f) {
        a.w.ray.reset();
        if (!a.think(t, f))
            continue;
        if (a.w.ray && *a.w.ray == wide::wide_world::ray_struck)
            struck = true;
        else if (a.w.ray && *a.w.ray == t)
            seen = true;
    }
    EXPECT_TRUE(struck) << "a hit is a ray that struck";
    EXPECT_TRUE(seen) << "a miss is a ray from the turret";
    EXPECT_GT(a.sounds, 0);

    // A missile that is not flown draws no ray.
    arena b(turret_numbers());
    const int u = b.turret({0, 0, 0});
    b.missile({0, 500, 0});
    for (int f = 0; f < 200; ++f)
        b.think(u, f);
    EXPECT_FALSE(b.w.ray.has_value());
    EXPECT_EQ(b.sounds, 0);
}

TEST(wide_turret, the_missile_the_pilot_flies_is_not_removed_at_once_but_burns_as_a_ship_does) {
    arena a(turret_numbers(25));
    const int t = a.turret({0, 0, 0});
    const int m = a.missile({0, 500, 0}, 1);
    a.w.viewpoint = m;
    int beat = 0;
    while (!(a.at(m).owner & 0x80) && beat < 4000)
        a.think(t, beat++);
    EXPECT_TRUE(a.at(m).owner & 0x80);
    EXPECT_NE(a.at(m).state(), 0) << "it stays while the view is on it";
    EXPECT_GT(a.at(m).timer, 0);
    EXPECT_EQ(a.at(t).target, -1);
}

TEST(wide_turret, the_same_fight_comes_out_the_same_and_a_turret_never_called_changes_nothing) {
    auto run = [](int damage, bool think) {
        arena a(turret_numbers(damage));
        const int t = a.turret({0, 0, 0});
        const int m = a.missile({0, 500, 0});
        for (int f = 0; f < 300; ++f) {
            if (think)
                a.think(t, f);
            frame_input in;
            a.w.step(in, nullptr);
            a.tell();
        }
        return std::array<std::uint64_t, 2>{a.w.hash(),
                                            static_cast<std::uint64_t>(a.at(m).damage_taken)};
    };
    EXPECT_EQ(run(25, true), run(25, true)) << "deterministic";
    EXPECT_NE(run(25, true)[1], 0u);
    // A pack without the number and a pack with it that no script calls fly the same fight.
    EXPECT_EQ(run(0, true), run(0, false));
    EXPECT_EQ(run(25, false)[0], run(0, false)[0]);
}
