// The blows of the wide world that the screen shows: a bolt, a missile, a ram, a beam or a ray that
// strikes a body is kept as a `strike` (where, what it did, how hard) when the pack asks
// (`hit_effects`), the record is not part of the fight's hash, and a blow that does harm may push
// the ship a little (`hit_nudge`). With the numbers at 0 nothing is kept and nothing is pushed.
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/wide_world.h"

#include <array>
#include <cstdint>
#include <cstdlib>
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

/// The player's models of the test: 0 a small craft, 1 the tug (the last of its five boxes is
/// its cabin); the enemy's model 0 a cube of 100 units.
hit_boxes::lists lists_for_the_test() {
    hit_boxes::lists lists;
    lists.player.push_back({box_of(-16, -33, -16, 32, 66, 32)});
    lists.player.push_back(
        {box_of(-215, -439, -68, 430, 700, 219), box_of(-116, 261, 90, 232, 107, 124)});
    lists.species.assign(3, {});
    lists.species[2] = {{box_of(-50, -50, -50, 100, 100, 100)}};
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

fight_world numbers(int effects = 1, int nudge = 0, int shake = 0) {
    fight_world n;
    n.hit_effects = effects, n.hit_nudge = nudge, n.hit_shake = shake;
    n.turret_damage = 25;
    n.drift_decay = 0, n.thrust_cancel = 0, n.spin_decay_frames = 0;
    return n;
}

struct arena {
    rig r;
    wide::wide_world w;
    explicit arena(const fight_world& n) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].radius = 300;
        w.bodies[0].hull = 100;
    }
    wide::body& at(int i) { return w.bodies[static_cast<std::size_t>(i)]; }
    /// A bolt (category 1) of `owner` at `where` (whole units) flying along +y.
    int bolt(std::array<int, 3> where, int owner, int damage = 40, int category = 1) {
        const int n = w.allocate();
        auto& o = at(n);
        o.set_state(static_cast<std::uint16_t>(category | owner << 8));
        o.model = 3;
        o.at = o.previous = {where[0] * unit, where[1] * unit, where[2] * unit};
        o.speed = 200;
        o.radius = 4;
        o.timer = 100;
        o.damage_dealt = damage;
        return n;
    }
    /// A still ship of the enemy at `where` (whole units).
    int ship(std::array<int, 3> where, int hull = 100000) {
        const int n = w.allocate();
        auto& o = at(n);
        o.set_state(0x205);
        o.model = 0x100;
        o.hull = hull;
        o.mass = 1000;
        o.at = o.previous = {where[0] * unit, where[1] * unit, where[2] * unit};
        o.radius = 70;
        return n;
    }
    int shields = 0;
    void frames(int n) {
        for (int f = 0; f < n; ++f) {
            frame_input in;
            in.shield_front = in.shield_back = shields;
            w.step(in, nullptr);
        }
    }
};

} // namespace

TEST(wide_strikes, with_no_number_in_the_pack_nothing_is_kept) {
    arena a(numbers(0));
    a.bolt({0, -700, 0}, 2);
    a.frames(30);
    EXPECT_TRUE(a.w.strikes.empty());
    EXPECT_GT(a.at(0).damage_taken, 0) << "the bolt did strike";
}

TEST(wide_strikes, an_enemy_bolt_on_the_tug_is_a_strike_on_its_hull_where_it_struck) {
    arena a(numbers());
    a.bolt({0, -700, 0}, 2, 40);
    a.frames(30);
    ASSERT_EQ(a.w.strikes.size(), 1u);
    const auto& s = a.w.strikes[0];
    EXPECT_EQ(s.how, strike::weapon::bolt);
    EXPECT_EQ(s.what, strike::result::hull);
    EXPECT_EQ(s.victim, 0);
    EXPECT_TRUE(s.ours);
    EXPECT_EQ(s.damage, 40);
    EXPECT_EQ(s.box, 0) << "the long hull box is the one it met first";
    // It met the hull's stern face: about 439 units behind the tug's middle, in the middle
    // across, and the direction says the same in the tug's own axes.
    EXPECT_NEAR(s.offset[1] / unit, -439, 30);
    EXPECT_NEAR(s.offset[0] / unit, 0, 4);
    EXPECT_LT(s.direction[1], 0);
}

TEST(wide_strikes, a_shot_the_shields_took_is_a_shield_strike_with_no_harm) {
    arena a(numbers());
    a.shields = 8;
    a.bolt({0, -700, 0}, 2, 40);
    a.frames(30);
    ASSERT_EQ(a.w.strikes.size(), 1u);
    EXPECT_EQ(a.w.strikes[0].what, strike::result::shield);
    EXPECT_EQ(a.w.strikes[0].damage, 0);
    EXPECT_EQ(a.at(0).damage_taken, 0);
}

TEST(wide_strikes, the_players_bolt_and_missile_on_an_enemy_ship_are_hull_strikes_on_it) {
    arena a(numbers());
    const int ship = a.ship({0, 2000, 0});
    a.at(0).at = a.at(0).previous = {50000 * unit, 0, 0}; // (the tug is out of the way)
    a.bolt({0, 1500, 0}, 1, 150);
    a.frames(20);
    ASSERT_EQ(a.w.strikes.size(), 1u);
    EXPECT_EQ(a.w.strikes[0].how, strike::weapon::bolt);
    EXPECT_EQ(a.w.strikes[0].victim, ship);
    EXPECT_FALSE(a.w.strikes[0].ours);
    EXPECT_EQ(a.w.strikes[0].damage, 150);
    EXPECT_NEAR(a.w.strikes[0].offset[1] / unit, -50, 8);
    a.w.strikes.clear();
    a.bolt({0, 1500, 0}, 1, 300, 2);
    a.at(a.w.count - 1).set_state(0x102);
    a.frames(20);
    ASSERT_GE(a.w.strikes.size(), 1u);
    EXPECT_EQ(a.w.strikes[0].how, strike::weapon::missile);
}

TEST(wide_strikes, a_bolt_the_armour_turns_aside_is_a_turned_strike) {
    auto n = numbers();
    n.world = fight_world::kind::wide;
    arena a(n);
    // A ship of small hull has no armour; one above `armour_hull` with a light bolt turns it.
    a.r.env.numbers.armour_hull = 1000;
    a.r.env.numbers.heavy_hit = 1000;
    const int ship = a.ship({0, 2000, 0}, 5000);
    a.at(0).at = a.at(0).previous = {50000 * unit, 0, 0};
    a.bolt({0, 1500, 0}, 1, 40);
    a.frames(20);
    ASSERT_EQ(a.w.strikes.size(), 1u);
    EXPECT_EQ(a.w.strikes[0].victim, ship);
    EXPECT_EQ(a.w.strikes[0].what, strike::result::turned);
    EXPECT_EQ(a.w.strikes[0].damage, 0);
}

TEST(wide_strikes, a_ram_is_a_strike_on_each_body_it_cost_and_on_the_tug_through_its_hit) {
    arena a(numbers());
    a.w.shield_front = a.w.shield_back = 0;
    const int ship = a.ship({0, 900, 0});
    a.at(ship).speed = 0;
    a.at(ship).drift = {0, -330 * 32, 0}; // (it comes in at the tug)
    a.frames(40);
    int on_tug = 0, on_ship = 0;
    for (const auto& s : a.w.strikes) {
        EXPECT_EQ(s.how, strike::weapon::ram);
        on_tug += s.victim == 0;
        on_ship += s.victim == ship;
        EXPECT_GT(s.damage, 0);
    }
    EXPECT_EQ(on_tug, 1);
    EXPECT_EQ(on_ship, 1);
}

TEST(wide_strikes, a_ray_that_lands_on_a_craft_is_a_strike_on_it) {
    arena a(numbers());
    const int t = a.w.allocate();
    auto& turret = a.at(t);
    turret.set_state(0x207);
    turret.hull = 1, turret.radius = 24;
    turret.top_speed = 2000 / 16, turret.turn_rate = 0;
    turret.at = turret.previous = {-3000 * unit, 0, 0};
    turret.target = -1;
    const int m = a.w.allocate();
    auto& craft = a.at(m);
    craft.set_state(0x102);
    craft.hull = 100000, craft.radius = 10;
    craft.at = craft.previous = {-3000 * unit, 500 * unit, 0};
    craft.target = -1;
    int landed = 0;
    for (int beat = 0; beat < 200 && landed == 0; ++beat) {
        a.w.beat = static_cast<std::uint16_t>(beat);
        a.w.turret_think(t);
        landed = static_cast<int>(a.w.strikes.size());
    }
    ASSERT_GT(landed, 0);
    EXPECT_EQ(a.w.strikes[0].how, strike::weapon::ray);
    EXPECT_EQ(a.w.strikes[0].victim, m);
    EXPECT_TRUE(a.w.strikes[0].ours);
    EXPECT_EQ(a.w.strikes[0].damage, 25);
}

TEST(wide_strikes, a_beam_with_no_place_strikes_the_nose_or_the_stern_by_where_it_came_from) {
    arena a(numbers());
    a.w.hit_player(40, 0);          // from in front
    a.w.hit_player(40, 0x7FFF - 1); // from behind
    ASSERT_EQ(a.w.strikes.size(), 2u);
    EXPECT_EQ(a.w.strikes[0].how, strike::weapon::beam);
    EXPECT_GT(a.w.strikes[0].offset[1], 0) << "at the nose";
    EXPECT_LT(a.w.strikes[1].offset[1], 0) << "at the stern";
    EXPECT_EQ(a.w.strikes[0].damage, 40);
}

TEST(wide_strikes, the_nudge_pushes_the_ship_along_the_blow_and_scales_with_damage) {
    arena a(numbers(1, 40));
    a.w.hit_player(40, 0); // a beam from in front
    const auto slow = a.at(0).drift;
    EXPECT_LT(slow.y, 0) << "pushed back from the front";
    arena b(numbers(1, 40));
    b.w.hit_player(80, 0);
    EXPECT_NEAR(b.at(0).drift.y, 2.0 * slow.y, 2);
    arena c(numbers(1, 40));
    c.w.hit_player(40, 0x7FFF - 1); // from behind
    EXPECT_GT(c.at(0).drift.y, 0);
    // A hit that the shields turn pushes nothing, and with the number at 0 nothing pushes.
    arena d(numbers(1, 40));
    d.w.shield_front = 8;
    d.w.hit_player(40, 0);
    EXPECT_EQ(d.at(0).drift, (wide::vec{}));
    arena e(numbers(1, 0));
    e.w.hit_player(40, 0);
    EXPECT_EQ(e.at(0).drift, (wide::vec{}));
}

TEST(wide_strikes, a_shot_with_a_momentum_of_its_own_is_not_nudged_a_second_time) {
    const auto fired = [](int mass, int nudge) {
        auto n = numbers(1, nudge);
        n.bolt_mass = mass;
        arena a(n);
        a.bolt({0, -700, 0}, 2, 40);
        a.frames(30);
        return a.at(0).drift;
    };
    // A bolt with no mass gives the nudge as its push; one with a mass gives its own momentum, and
    // the nudge adds nothing to that.
    EXPECT_NE(fired(0, 40), fired(0, 0));
    EXPECT_EQ(fired(700, 40), fired(700, 0));
    EXPECT_NE(fired(700, 0), fired(0, 0));
}

TEST(wide_strikes, the_record_is_not_part_of_the_fights_hash) {
    arena a(numbers(1)), b(numbers(0));
    for (auto* x : {&a, &b}) {
        x->bolt({0, -700, 0}, 2, 40);
        x->frames(30);
    }
    EXPECT_FALSE(a.w.strikes.empty());
    EXPECT_TRUE(b.w.strikes.empty());
    // (The two worlds differ in a number the hash may count: take it from both.)
    b.w.strikes = a.w.strikes;
    a.w.strikes.clear();
    b.w.strikes.clear();
    EXPECT_EQ(a.w.hash(), b.w.hash());
}

// What the step tells of a blow on the ship and of a ship destroyed, for the scripts: what struck
// and whether the shields took it, and whose ship was destroyed and its model. (Told only: the
// fight is the same.)
TEST(wide_strikes, a_blow_on_the_ship_and_a_ship_destroyed_say_what_they_were) {
    arena a(numbers(0));
    a.w.shield_front = 8;
    a.w.hit_player(40, 0); // a beam from in front, which the shields take
    a.w.shield_front = 0;
    a.w.hit_player(40, 0);
    ASSERT_GE(a.w.events.size(), 2u);
    EXPECT_EQ(a.w.events[0].what, event::kind::player_struck);
    EXPECT_EQ(a.w.events[0].value, 40);
    EXPECT_EQ(a.w.events[0].other, event::struck(event::blow::beam, true));
    EXPECT_EQ(a.w.events[1].what, event::kind::player_struck);
    EXPECT_EQ(a.w.events[1].other, event::struck(event::blow::beam, false));
    a.w.events.clear();
    a.bolt({0, -700, 0}, 2, 40);
    a.frames(20);
    ASSERT_FALSE(a.w.events.empty());
    EXPECT_EQ(a.w.events[0].what, event::kind::player_struck);
    EXPECT_EQ(a.w.events[0].other & 0xFF, static_cast<int>(event::blow::bolt));

    arena b(numbers(0));
    const int ship = b.ship({0, 2000, 0}, 1);
    b.at(0).at = b.at(0).previous = {50000 * unit, 0, 0}; // (the tug is out of the way)
    b.bolt({0, 1500, 0}, 1, 4000);
    b.frames(20);
    int told = 0;
    for (const auto& e : b.w.events)
        if (e.what == event::kind::ship_destroyed) {
            ++told;
            EXPECT_EQ(e.value, ship);
            EXPECT_EQ(e.other, 0x100) << "its model";
            EXPECT_EQ(e.species, 2) << "an enemy's ship";
        }
    EXPECT_EQ(told, 1);
}
