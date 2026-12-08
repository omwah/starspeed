// Momentum of shots, blasts and recoil in the wide world: a bolt that strikes gives the body its
// momentum at the place it struck (momentum kept, a spin from a hit off the middle, nothing when
// the pack gives no mass), firing gives the shooter the equal and opposite recoil, and a blast
// pushes by distance and nothing beyond its reach.
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/wide_world.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

using real = long double;

std::vector<std::uint8_t> weapon_table() {
    return {0x90,          0x01, 100, 0, 0, 0, /*parts*/ 0, 0, 2, 0, /*guidance*/ 0, 1, 0, 0,
            /*speed*/ 100, 100,  200, 0};
}

hit_box box_of(int x, int y, int z, int dx, int dy, int dz) {
    hit_box b;
    b.x = static_cast<std::int16_t>(x), b.y = static_cast<std::int16_t>(y),
    b.z = static_cast<std::int16_t>(z);
    b.dx = static_cast<std::int16_t>(dx), b.dy = static_cast<std::int16_t>(dy),
    b.dz = static_cast<std::int16_t>(dz);
    return b;
}

/// The test's own species: model 0 a long ship, model 1 a cube of 100 units a side about its
/// origin (its centre of mass is at its origin).
hit_boxes::lists lists_for_the_test() {
    hit_boxes::lists lists;
    lists.player.push_back({box_of(-20, -60, -20, 40, 120, 40)});
    // (Model 5: a small craft whose boxes lie 60 units below its origin, so that its centre of
    // mass is not where its guns are.)
    lists.player.resize(5);
    lists.player.push_back({box_of(-20, -60, -80, 40, 120, 40)});
    lists.species.assign(3, {});
    lists.species[2] = {
        {box_of(-150, -800, -150, 300, 1600, 300), box_of(-500, 500, -150, 1000, 300, 300)},
        {box_of(-50, -50, -50, 100, 100, 100)}};
    return lists;
}

struct rig {
    weapon_stats weapons{weapon_table()};
    hit_boxes boxes;
    core::msc_lcg rng{1};
    environment env;
    rig() : boxes(lists_for_the_test()), env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons} {
        env.shape.objects = 64;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

/// A fight in which only what is tested acts: bumps are rigid, nothing decays, nothing is
/// thrust-cancelled.
fight_world base_numbers() {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0, n.thrust_cancel = 0;
    n.rigid_contacts = 1;
    n.spin_cap = n.rigid_spin_cap = 4000;
    return n;
}

struct arena {
    rig r;
    wide::wide_world w;
    explicit arena(const fight_world& n) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].at = {-100000000, 0, 0}; // (far away)
    }
    wide::body& at(int i) { return w.bodies[static_cast<std::size_t>(i)]; }
    /// A still ship of the test's model `model` (owner 2, category 5) of mass `mass`.
    int ship(int model, int mass, wide::vec where) {
        const int n = w.allocate();
        auto& o = at(n);
        o.set_state(0x205);
        o.model = static_cast<std::uint16_t>(0x100 | model);
        o.hull = 20000;
        o.mass = mass;
        o.at = o.previous = where;
        o.radius = static_cast<std::int32_t>(w.shape_of_body(n).bound >> 8);
        return n;
    }
    /// A bolt of owner 1 at `where` flying along +y at `speed`.
    int bolt(wide::vec where, int speed) {
        const int n = w.allocate();
        auto& o = at(n);
        o.set_state(0x101);
        o.model = 3;
        o.at = o.previous = where;
        o.speed = speed;
        o.radius = 4;
        o.timer = 100;
        o.damage_dealt = 1;
        return n;
    }
    void frame() {
        frame_input in;
        w.step(in, nullptr);
    }
};

std::int64_t momentum(const arena& a, int i, int axis, std::int64_t mass) {
    const auto v = a.w.velocity_of(a.w.bodies[static_cast<std::size_t>(i)]);
    return mass * (axis == 0 ? v.x : axis == 1 ? v.y : v.z);
}

constexpr int fps = 32; // fine units a frame in a speed unit (the rig's `move_ticks` 4)

} // namespace

TEST(wide_impulse,
     a_bolt_of_the_mass_of_a_ship_head_on_shares_its_momentum_with_it_to_the_rounding) {
    auto n = base_numbers();
    n.bolt_mass = 3200 * 1000; // as heavy as the ship it strikes
    arena a(n);
    const int ship = a.ship(1, 3200, {0, 3000 * 256, 0});
    a.bolt({0, 2800 * 256, 0}, 100);
    const std::int64_t bolt_before = std::int64_t{3200} * 100 * fps; // the bolt's momentum
    for (int f = 0; f < 20 && a.at(ship).drift.y == 0; ++f)
        a.frame();
    // The two stick: each ends at half the bolt's speed, and what the ship gained the bolt lost.
    const std::int64_t gained = momentum(a, ship, 1, 3200);
    EXPECT_NEAR(static_cast<double>(gained), static_cast<double>(bolt_before) / 2, 3200);
    EXPECT_NEAR(static_cast<double>(a.at(ship).drift.y), 100.0 * fps / 2, 1);
    EXPECT_EQ(a.at(ship).drift.x, 0);
    EXPECT_EQ(a.at(ship).drift.z, 0);
    // A hit through the middle of a cube turns nothing.
    EXPECT_EQ(a.at(ship).spin, (wide::vec{}));
}

TEST(wide_impulse, a_lighter_bolt_gives_the_reduced_mass_times_the_speed_and_a_heavier_body_less) {
    auto n = base_numbers();
    n.bolt_mass = 4000; // 4 mass units
    arena a(n);
    const int light = a.ship(1, 512, {0, 3000 * 256, 0});
    const int heavy = a.ship(1, 3200, {20000 * 256, 3000 * 256, 0});
    a.bolt({0, 2800 * 256, 0}, 1000);
    a.bolt({20000 * 256, 2800 * 256, 0}, 1000);
    for (int f = 0; f < 4; ++f)
        a.frame();
    const double v = 1000.0 * fps;
    EXPECT_NEAR(static_cast<double>(a.at(light).drift.y), v * 4 / (4 + 512), 2);
    EXPECT_NEAR(static_cast<double>(a.at(heavy).drift.y), v * 4 / (4 + 3200), 2);
    EXPECT_GT(a.at(light).drift.y, 5 * a.at(heavy).drift.y);
}

TEST(wide_impulse, a_bolt_off_the_middle_turns_the_body_the_other_way_for_the_other_side) {
    auto n = base_numbers();
    n.bolt_mass = 200000;
    arena a(n);
    const int right = a.ship(1, 1000, {0, 3000 * 256, 0});
    const int left = a.ship(1, 1000, {20000 * 256, 3000 * 256, 0});
    const int centred = a.ship(1, 1000, {40000 * 256, 3000 * 256, 0});
    a.bolt({40 * 256, 2800 * 256, 0}, 500);
    a.bolt({20000 * 256 - 40 * 256, 2800 * 256, 0}, 500);
    a.bolt({40000 * 256, 2800 * 256, 0}, 500);
    for (int f = 0; f < 6; ++f)
        a.frame();
    EXPECT_NE(a.at(right).spin.z, 0);
    EXPECT_EQ(a.at(left).spin.z, -a.at(right).spin.z) << "the mirror hit turns it the other way";
    EXPECT_EQ(a.at(right).spin.x, 0);
    EXPECT_EQ(a.at(centred).spin, (wide::vec{}));
    // Both are pushed along the bolt just the same.
    EXPECT_EQ(a.at(right).drift.y, a.at(left).drift.y);
    EXPECT_EQ(a.at(right).drift.y, a.at(centred).drift.y);
}

TEST(wide_impulse, the_spin_a_bolt_gives_is_held_to_the_spin_cap) {
    auto n = base_numbers();
    n.bolt_mass = 60000 * 1000;
    n.rigid_spin_cap = n.spin_cap = 10;
    arena a(n);
    const int s = a.ship(1, 600, {0, 3000 * 256, 0});
    a.bolt({45 * 256, 2800 * 256, 0}, 1000);
    for (int f = 0; f < 6; ++f)
        a.frame();
    EXPECT_EQ(std::abs(a.at(s).spin.z), 10 << 16);
}

TEST(wide_impulse, a_pack_without_masses_moves_nothing_and_the_fight_is_as_it_was) {
    // The numbers all 0: a bolt strikes, firing and a blast do nothing to the motion, and the
    // world hashes as one made without the keys.
    arena with(base_numbers()), without(base_numbers());
    for (auto* a : {&with, &without}) {
        a->ship(1, 1000, {0, 3000 * 256, 0});
        a->bolt({0, 2800 * 256, 0}, 1000);
    }
    for (int f = 0; f < 10; ++f) {
        with.frame();
        without.frame();
    }
    EXPECT_EQ(with.at(2).drift, (wide::vec{}));
    EXPECT_EQ(with.w.hash(), without.w.hash());
    const fight_world d;
    EXPECT_EQ(d.bolt_mass, 0);
    EXPECT_EQ(d.missile_mass, 0);
    EXPECT_EQ(d.recoil_fraction, 0);
    EXPECT_EQ(d.blast_impulse, 0);
    EXPECT_EQ(d.blast_radius, 0);
}

TEST(wide_impulse, firing_gives_the_shooter_the_equal_and_opposite_recoil) {
    auto n = base_numbers();
    n.bolt_mass = 5000;
    n.recoil_fraction = 1000;
    arena a(n);
    const int ship = a.ship(0, 2000, {0, 0, 0});
    const int before = a.w.count;
    a.w.fire_cannon(ship, 0, 2000);
    int shot = -1;
    for (int i = before; i < a.w.count; ++i)
        if (a.at(i).category == 1)
            shot = i;
    ASSERT_GE(shot, 0);
    // The ship's momentum and the bolt's (what the bolt carries of the ship's velocity apart, the
    // ship was still): equal and opposite on every axis, to a rounding of the ship's mass.
    const auto v = a.w.velocity_of(a.at(shot));
    EXPECT_GT(std::abs(v.y), 0);
    EXPECT_NEAR(static_cast<double>(a.at(ship).drift.x) * 2000.0, -static_cast<double>(v.x) * 5.0,
                2000);
    EXPECT_NEAR(static_cast<double>(a.at(ship).drift.y) * 2000.0, -static_cast<double>(v.y) * 5.0,
                2000);
    EXPECT_NEAR(static_cast<double>(a.at(ship).drift.z) * 2000.0, -static_cast<double>(v.z) * 5.0,
                2000);
    EXPECT_LT(a.at(ship).drift.y, 0) << "the ship is pushed back";
    // Half the recoil gives half the push.
    auto half = n;
    half.recoil_fraction = 500;
    arena b(half);
    const int ship_b = b.ship(0, 2000, {0, 0, 0});
    b.w.fire_cannon(ship_b, 0, 2000);
    EXPECT_NEAR(static_cast<double>(b.at(ship_b).drift.y), a.at(ship).drift.y / 2.0, 1);
    // No recoil without the fraction, and none without a mass.
    for (const auto& numbers : {[&] {
                                    auto m = n;
                                    m.recoil_fraction = 0;
                                    return m;
                                }(),
                                [&] {
                                    auto m = n;
                                    m.bolt_mass = 0;
                                    return m;
                                }()}) {
        arena c(numbers);
        const int s = c.ship(0, 2000, {0, 0, 0});
        c.w.fire_cannon(s, 0, 2000);
        EXPECT_EQ(c.at(s).drift, (wide::vec{}));
    }
}

TEST(wide_impulse, a_launched_craft_kicks_the_player_back_and_the_player_is_struck_like_a_ship) {
    auto n = base_numbers();
    n.missile_mass = 20000; // 20 mass units
    n.recoil_fraction = 1000;
    n.player_mass = 512;
    arena a(n);
    a.at(0).at = {0, 0, 0};
    const int m = a.w.launch_missile(0, -1);
    ASSERT_GE(m, 0);
    const auto v = a.w.velocity_of(a.at(m));
    const double expect = -static_cast<double>(v.y) * 20.0 / 512.0;
    EXPECT_NEAR(static_cast<double>(a.at(0).drift.y), expect, 1.5);
    EXPECT_LT(a.at(0).drift.y, 0);
    // A pod or a probe is put out, not fired: no kick.
    arena b(n);
    b.at(0).at = {0, 0, 0};
    ASSERT_GE(b.w.launch_pod(), 0);
    EXPECT_EQ(b.at(0).drift, (wide::vec{}));
    ASSERT_GE(b.w.launch_probe(), 0);
    EXPECT_EQ(b.at(0).drift, (wide::vec{}));
}

TEST(wide_impulse, a_blast_pushes_by_distance_away_from_itself_and_nothing_beyond_its_reach) {
    auto n = base_numbers();
    n.blast_impulse = 2000;
    n.blast_radius = 1000;
    arena a(n);
    const int victim = a.ship(1, 3200, {0, 0, 0});
    const int near = a.ship(1, 1000, {500 * 256, 0, 0});
    const int nearer = a.ship(1, 1000, {0, 0, 250 * 256});
    const int far = a.ship(1, 1000, {0, -1100 * 256, 0});
    const int edge = a.ship(1, 1000, {-1000 * 256, 0, 0});
    a.w.explode(victim);
    // The impulse at the middle: mass 3200 times 2 speed units (64 fine units): 3200 * 2 * 32.
    const double whole = 3200.0 * 2 * fps;
    EXPECT_NEAR(static_cast<double>(a.at(near).drift.x), whole * 0.5 / 1000, 1);
    EXPECT_EQ(a.at(near).drift.y, 0);
    EXPECT_EQ(a.at(near).drift.z, 0);
    EXPECT_NEAR(static_cast<double>(a.at(nearer).drift.z), whole * 0.75 / 1000, 1);
    EXPECT_EQ(a.at(far).drift, (wide::vec{})) << "past the radius";
    EXPECT_EQ(a.at(edge).drift, (wide::vec{})) << "at the radius the push has fallen to nothing";
    // (A body pushed through its middle is not turned.)
    EXPECT_EQ(a.at(near).spin, (wide::vec{}));
    // Without the pack's numbers nothing moves.
    arena off(base_numbers());
    const int v2 = off.ship(1, 3200, {0, 0, 0});
    const int n2 = off.ship(1, 1000, {500 * 256, 0, 0});
    off.w.explode(v2);
    EXPECT_EQ(off.at(n2).drift, (wide::vec{}));
}

TEST(wide_impulse, a_game_may_have_a_blast_push_a_small_body_less_by_the_square_of_its_size) {
    // Four bodies of one mass at one distance, on four sides of the blast: of half, once and
    // twice the player's radius, and the player's ship itself.
    const auto flown = [](int by_size) {
        auto n = base_numbers();
        n.blast_impulse = 2000;
        n.blast_radius = 1000;
        n.blast_by_size = by_size;
        arena a(n);
        const int players = a.at(0).radius;
        EXPECT_GT(players, 1);
        const int victim = a.ship(1, 3200, {0, 0, 0});
        const int half = a.ship(1, 1000, {500 * 256, 0, 0});
        const int equal = a.ship(1, 1000, {-500 * 256, 0, 0});
        const int twice = a.ship(1, 1000, {0, 0, 500 * 256});
        a.at(half).radius = players / 2;
        a.at(equal).radius = players;
        a.at(twice).radius = players * 2;
        a.at(0).at = a.at(0).previous = {0, 500 * 256, 0};
        a.w.explode(victim);
        const double share = static_cast<double>(players / 2) * (players / 2) /
                             (static_cast<double>(players) * players);
        return std::array<double, 5>{static_cast<double>(a.at(half).drift.x),
                                     static_cast<double>(-a.at(equal).drift.x),
                                     static_cast<double>(a.at(twice).drift.z),
                                     static_cast<double>(a.at(0).drift.y), share};
    };
    const auto off = flown(0), on = flown(1);
    ASSERT_GT(off[0], 100);
    EXPECT_EQ(off[0], off[1]) << "without the number, size is nothing to a blast";
    EXPECT_NEAR(on[0], off[0] * on[4], 2) << "half the radius, about a quarter of the push";
    EXPECT_EQ(on[1], off[1]) << "a body of the player's size, as before";
    EXPECT_EQ(on[2], off[2]) << "a larger body, no more than the whole";
    EXPECT_EQ(on[3], off[3]) << "the player's ship, as before";
    EXPECT_GT(on[3], 0);
    EXPECT_EQ(fight_world{}.blast_by_size, 0);
}

TEST(wide_impulse, a_blast_beside_a_long_ship_turns_it_as_well_as_pushing_it) {
    auto n = base_numbers();
    n.blast_impulse = 20000;
    n.blast_radius = 4000;
    arena a(n);
    const int victim = a.ship(1, 3200, {0, 0, 0});
    // The long ship lies along y with its middle 1200 units off the blast on x, the blast level
    // with its forward end (box 2 sticks out ahead of its middle).
    const int ship = a.ship(0, 1000, {1200 * 256, -600 * 256, 0});
    a.w.explode(victim);
    EXPECT_GT(a.at(ship).drift.x, 0);
    EXPECT_NE(a.at(ship).spin, (wide::vec{}));
}

TEST(wide_impulse, an_impulse_on_a_body_is_a_change_of_velocity_and_the_moment_of_its_spin) {
    wide::motion m;
    m.mass = 1000;
    m.gyration = 100 * 256;
    m.where.at = {1000, 2000, 3000};
    wide::contact_numbers n;
    n.spin_cap = 0x7FFF0000;
    n.spin_scale = 250;
    for (const bool rigid : {false, true}) {
        n.rigid = rigid;
        // Through the origin: only a change of velocity (the impulse over the mass, to a rounding).
        const auto through = wide::impulse_on(m, m.where.at, {5000000, -2500000, 750000}, n);
        EXPECT_EQ(through.dv, (wide::vec{5000, -2500, 750}));
        EXPECT_EQ(through.dspin, (wide::vec{}));
        // Off to the right (+x), pushed ahead (+y): a turn about z, and equal and opposite for the
        // mirror.
        const wide::vec side{m.where.at.x + 50 * 256, m.where.at.y, m.where.at.z};
        const wide::vec other{m.where.at.x - 50 * 256, m.where.at.y, m.where.at.z};
        const auto a = wide::impulse_on(m, side, {0, 1000000, 0}, n);
        const auto b = wide::impulse_on(m, other, {0, 1000000, 0}, n);
        EXPECT_NE(a.dspin.z, 0) << rigid;
        EXPECT_EQ(a.dspin.z, -b.dspin.z) << rigid;
        EXPECT_EQ(a.dspin.x, 0);
        EXPECT_EQ(a.dv, b.dv);
        // No spin cap, no spin.
        auto none = n;
        none.spin_cap = 0;
        EXPECT_EQ(wide::impulse_on(m, side, {0, 1000000, 0}, none).dspin, (wide::vec{}));
        // The cap holds.
        auto held = n;
        held.spin_cap = 1000;
        const auto c = wide::impulse_on(m, side, {0, 100000000, 0}, held);
        EXPECT_EQ(std::abs(c.dspin.z), 1000);
    }
}

TEST(wide_impulse, a_launched_craft_has_one_mass_for_its_recoil_its_bump_and_its_blast) {
    auto n = base_numbers();
    n.missile_mass = 12000; // 12 mass units
    n.recoil_fraction = 1000;
    n.player_mass = 512;
    n.blast_impulse = 2000;
    n.blast_radius = 1000;
    // Type 0 is the armed free missile (a hull of 1), type 1 the armed homing one, type 2 the
    // craft that does no damage by itself (a hull of the craft's radius): each weighs the pack's
    // 12 whatever its hull.
    for (const int type : {0, 1, 2}) {
        arena a(n);
        a.at(0).at = {0, 0, 0};
        const int m = a.w.launch_missile(type, -1);
        ASSERT_GE(m, 2) << type;
        EXPECT_EQ(a.w.mass_of(m), 12) << type;
        // Recoil: the ship's momentum is the craft's, the other way, to the ship's rounding.
        const auto v = a.w.velocity_of(a.at(m));
        EXPECT_NEAR(static_cast<double>(a.at(0).drift.y) * 512.0, -static_cast<double>(v.y) * 12.0,
                    512.0)
            << type;
        // Blast: it pushes by the same mass at the middle (12 units at 2 speed units, halved at
        // half the radius), on a light ship in reach.
        const auto where = a.at(m).at;
        const int ship = a.ship(1, 10, {where.x + 500 * 256, where.y, where.z});
        a.w.explode(m);
        EXPECT_NEAR(static_cast<double>(a.at(ship).drift.x) * 10.0, 12.0 * 2 * fps * 0.5, 10.0)
            << type;
    }
    // Without the pack's mass the craft weighs what its hull does, as it did.
    auto bare = n;
    bare.missile_mass = 0, bare.recoil_fraction = 0;
    arena b(bare);
    const int m = b.w.launch_missile(2, -1);
    ASSERT_GE(m, 2);
    EXPECT_EQ(b.w.mass_of(m), b.at(m).hull);
}

TEST(wide_impulse, a_craft_that_bumps_a_ship_keeps_the_momentum_it_was_launched_with) {
    // The launched craft (the hornet's kind, a hull and a mass of its own) flies into a still
    // ship and the two bump: the momentum of the pair is the same before and after, the craft's
    // counted at the mass the launch gave it.
    auto n = base_numbers();
    n.missile_mass = 12000;
    n.recoil_fraction = 1000;
    n.player_mass = 512;
    for (const int type : {2}) {
        arena a(n);
        a.at(0).at = {0, 0, 0};
        const int m = a.w.launch_missile(type, -1);
        ASSERT_GE(m, 2);
        auto& c = a.at(m);
        c.grace = 0;
        c.speed = 0;
        c.top_speed = 0;
        const int ship = a.ship(1, 1700, {20000 * 256, 20000 * 256, 0});
        c.at = c.previous = {20000 * 256, 20000 * 256 - 90 * 256, 0};
        c.drift = {0, 150 * fps, 0};
        const auto before = momentum(a, m, 1, a.w.mass_of(m)) + momentum(a, ship, 1, 1700);
        for (int f = 0; f < 6; ++f)
            a.frame();
        const auto after = momentum(a, m, 1, a.w.mass_of(m)) + momentum(a, ship, 1, 1700);
        EXPECT_GT(a.at(ship).drift.y, 0) << "the ship was struck (type " << type << ")";
        EXPECT_NEAR(static_cast<double>(after), static_cast<double>(before), 1700.0 + 12.0) << type;
    }
}

TEST(wide_impulse, a_blast_that_pushes_a_body_into_another_makes_no_energy_by_the_contact) {
    // Recoil, blast and contact together: a blast pushes a ship toward another that is still,
    // they bump, and the energy of the pair after the bump is the push's (less what the bump
    // takes out): the contact makes none.
    auto n = base_numbers();
    n.blast_impulse = 6000;
    n.blast_radius = 1500;
    n.missile_mass = 12000;
    n.recoil_fraction = 1000;
    arena a(n);
    const int victim = a.ship(1, 3200, {20000 * 256, 20000 * 256, 0});
    const int pushed = a.ship(1, 400, {20000 * 256 + 300 * 256, 20000 * 256, 0});
    const int block = a.ship(1, 1000, {20000 * 256 + 420 * 256, 20000 * 256, 0});
    a.w.explode(victim);
    const auto energy = [&](int i, int mass) {
        const auto v = a.w.velocity_of(a.at(i));
        return static_cast<real>(mass) *
               (static_cast<real>(v.x) * v.x + static_cast<real>(v.y) * v.y +
                static_cast<real>(v.z) * v.z) /
               2;
    };
    const real pushed_energy = energy(pushed, 400) + energy(block, 1000);
    ASSERT_GT(a.at(pushed).drift.x, 0) << "the blast pushed it";
    const std::int64_t p_before = momentum(a, pushed, 0, 400) + momentum(a, block, 0, 1000);
    for (int f = 0; f < 30; ++f)
        a.frame();
    const real after = energy(pushed, 400) + energy(block, 1000);
    EXPECT_LE(after, pushed_energy * 1.001L) << "a bump takes energy out and puts none in";
    const std::int64_t p_after = momentum(a, pushed, 0, 400) + momentum(a, block, 0, 1000);
    EXPECT_NEAR(static_cast<double>(p_after), static_cast<double>(p_before), 1400.0 * 2);
}

TEST(wide_impulse, a_craft_pushed_out_of_its_bay_does_not_steer_until_the_push_is_over) {
    // A guided craft (a homing missile) asked to turn while it is pushed out does not turn, and
    // it turns once the push is over. (A homing craft aims itself each frame: what it is asked is
    // its own.)
    auto n = base_numbers();
    n.shots_inherit_velocity = 1;
    arena a(n);
    a.r.weapons.eject_frames[1] = 8;
    a.r.weapons.eject_speed[1] = 40;
    a.at(0).at = {0, 0, 0};
    const int m = a.w.launch_missile(1, -1);
    ASSERT_GE(m, 2);
    ASSERT_EQ(a.at(m).kind, 1) << "guided";
    ASSERT_EQ(a.at(m).eject, 8);
    a.at(m).turn_rate = 4000;
    const auto heading = a.at(m).heading16();
    for (int f = 0; f < 7; ++f) {
        a.at(m).want_yaw = 3000;
        a.at(m).want_pitch = 2000;
        a.frame();
        ASSERT_GT(a.at(m).eject, 0) << f;
        EXPECT_EQ(a.at(m).heading16(), heading) << "no steering while it is pushed, frame " << f;
        EXPECT_EQ(a.at(m).speed, 0);
    }
    // Then the drive lights and the craft steers as any does.
    for (int f = 0; f < 4; ++f) {
        a.at(m).want_yaw = 3000;
        a.frame();
    }
    EXPECT_NE(a.at(m).heading16(), heading);
}

TEST(wide_impulse,
     a_pushed_craft_takes_its_push_back_in_equal_steps_and_the_tug_feels_nothing_more) {
    auto n = base_numbers();
    n.shots_inherit_velocity = 1;
    n.recoil_fraction = 1000;
    n.missile_mass = 2000;
    arena off(n), on(n);
    int m_off = -1, m_on = -1;
    const auto launch = [&](arena& a, int release) {
        a.r.weapons.eject_frames[1] = 6;
        a.r.weapons.eject_speed[1] = 40;
        a.r.weapons.eject_release_frames[1] = release;
        a.at(0).at = {0, 0, 0};
        a.at(0).drift = {640, 1280, 0};
        return a.w.launch_missile(1, -1);
    };
    m_off = launch(off, 0);
    m_on = launch(on, 5);
    ASSERT_GE(m_off, 2);
    ASSERT_GE(m_on, 2);
    EXPECT_EQ(off.at(0).drift, on.at(0).drift) << "the launch's recoil is the same";
    const auto start = on.at(m_on).drift;
    for (int f = 0; f < 6; ++f) {
        off.frame(), on.frame();
        EXPECT_EQ(on.at(m_on).drift, start) << "the push is held while the craft is pushed, " << f;
    }
    const auto tug_before = on.w.velocity_of(on.at(0));
    for (int f = 0; f < 5; ++f)
        on.frame();
    EXPECT_EQ(on.at(m_on).release_left, 0);
    EXPECT_EQ(on.at(m_on).release_push, (wide::vec{}));
    // What is left in the drift is the tug's way alone; without the key the push stays.
    EXPECT_EQ(on.at(m_on).drift, (wide::vec{640, 1280, 0}));
    EXPECT_NE(off.at(m_off).drift, on.at(m_on).drift);
    EXPECT_EQ(on.w.velocity_of(on.at(0)), tug_before) << "taking it back is no reaction on the tug";
}

TEST(wide_impulse, a_pack_that_leaves_the_release_out_hashes_as_it_did) {
    auto n = base_numbers();
    n.shots_inherit_velocity = 1;
    arena with(n), without(n);
    with.r.weapons.eject_frames[1] = 4, without.r.weapons.eject_frames[1] = 4;
    with.r.weapons.eject_speed[1] = 40, without.r.weapons.eject_speed[1] = 40;
    with.r.weapons.eject_release_frames[1] = 0;
    with.at(0).at = {0, 0, 0};
    without.at(0).at = {0, 0, 0};
    ASSERT_GE(with.w.launch_missile(1, -1), 2);
    ASSERT_GE(without.w.launch_missile(1, -1), 2);
    for (int f = 0; f < 10; ++f)
        with.frame(), without.frame();
    EXPECT_EQ(with.w.hash(), without.w.hash());
}

TEST(wide_impulse,
     a_flown_crafts_recoil_can_act_through_its_centre_of_mass_and_turn_it_not_at_all) {
    // The craft's blasters sit on its origin's level and its boxes (so its centre of mass) lie
    // below that: with the recoil taken at the muzzle each volley turns it about its sideways
    // axis, and a craft that is flown has nothing to hold it.
    auto n = base_numbers();
    n.bolt_mass = 700;
    n.recoil_fraction = 1000;
    n.missile_mass = 12000;
    const auto volley = [&](int through_centre, bool craft) {
        auto m = n;
        m.craft_recoil_centre = through_centre;
        arena a(m);
        const int c = a.w.allocate();
        auto& o = a.at(c);
        o.set_state(craft ? 0x103 : 0x205);
        o.model = 5;
        o.hull = 20000;
        o.mass = 12;
        o.at = o.previous = {0, 0, 0};
        o.radius = static_cast<std::int32_t>(a.w.shape_of_body(c).bound >> 8);
        a.w.fire_blasters(c, 2, 2000);
        return o;
    };
    const auto muzzle = volley(0, true);
    EXPECT_NE(muzzle.spin.x, 0) << "taken at the muzzle, a volley turns the craft";
    const auto centre = volley(1, true);
    EXPECT_EQ(centre.spin, (wide::vec{})) << "taken through the centre it does not";
    EXPECT_EQ(centre.drift, muzzle.drift) << "and the push is the same";
    EXPECT_LT(centre.drift.y, 0);
    // Only a craft that is flown: a ship (as an enemy's) is turned as it was.
    EXPECT_EQ(volley(1, false).spin, muzzle.spin);
    const fight_world d;
    EXPECT_EQ(d.craft_recoil_centre, 0);
}

TEST(wide_impulse, a_flown_crafts_bolts_may_have_a_mass_of_their_own_for_the_kick_and_the_strike) {
    auto n = base_numbers();
    n.bolt_mass = 700;
    n.recoil_fraction = 1000;
    n.craft_recoil_centre = 1;
    // A craft of 12 fires its two blasters at a ship of 200 straight ahead of it.
    struct outcome {
        std::int32_t kick = 0, shove = 0, harm = 0, bolt_mass = 0;
    };
    const auto shot = [&](int own, bool craft) {
        auto m = n;
        m.blaster_bolt_mass = own;
        arena a(m);
        const int c = a.w.allocate();
        auto& o = a.at(c);
        o.set_state(craft ? 0x103 : 0x205);
        o.model = 5;
        o.hull = 20000;
        o.mass = 12;
        o.radius = static_cast<std::int32_t>(a.w.shape_of_body(c).bound >> 8);
        const int target = a.ship(1, 200, {0, 150 * 256, 0});
        a.at(target).hull = 100; // (no armour that turns a small bolt aside)
        a.w.fire_blasters(c, 2, 150);
        outcome out;
        out.kick = -a.at(c).drift.y;
        for (int i = 0; i < a.w.count; ++i)
            if (a.at(i).category == 1) {
                out.bolt_mass = a.at(i).shot_mass;
                EXPECT_EQ(a.at(i).speed, a.r.env.numbers.bolt_speed);
            }
        // (The bolts alone: the shooter is taken out, so that nothing else moves the ship.)
        a.at(c).set_state(0);
        for (int f = 0; f < 40; ++f)
            a.frame();
        out.shove = a.at(target).drift.y;
        out.harm = a.at(target).damage_taken;
        return out;
    };
    const auto heavy = shot(0, true);
    const auto light = shot(70, true);
    ASSERT_GT(heavy.harm, 0);
    EXPECT_EQ(light.harm, heavy.harm) << "a lighter bolt does the same damage";
    EXPECT_EQ(heavy.bolt_mass, 0);
    EXPECT_EQ(light.bolt_mass, 70);
    // The kick and the push on what is struck are both a tenth, as the one mass says.
    EXPECT_GT(light.kick, 0);
    EXPECT_NEAR(light.kick * 10, heavy.kick, 20);
    EXPECT_GT(light.shove, 0);
    EXPECT_NEAR(light.shove * 10, heavy.shove, 20);
    // Momentum is kept: what the ship of 200 gains is what the craft of 12 took back.
    EXPECT_NEAR(200 * light.shove, 12 * light.kick, 200);
    EXPECT_NEAR(200 * heavy.shove, 12 * heavy.kick, 400);
    // Only a craft that is flown: a ship that fires the same guns keeps the pack's bolt.
    const auto ship = shot(70, false);
    EXPECT_EQ(ship.bolt_mass, 0);
    EXPECT_EQ(ship.kick, heavy.kick);
    EXPECT_EQ(fight_world{}.blaster_bolt_mass, 0);
}

TEST(wide_impulse, a_light_ship_may_keep_the_attitude_hold_of_a_heavier_one) {
    auto n = base_numbers();
    n.hold_torque = 40;
    n.hold_mass_ref = 1100;
    n.rigid_spin_cap = 4000;
    // The spin a ship has lost after a frame of its hold.
    const auto held = [&](int mass, int hold_mass) {
        arena a(n);
        const int ship = a.ship(1, mass, {0, 0, 0});
        a.at(ship).hold_mass = hold_mass;
        a.at(ship).spin = {0, 0, 300 << 16};
        const auto before = a.at(ship).spin.z;
        a.frame();
        return before - a.at(ship).spin.z;
    };
    ASSERT_GT(held(1100, 0), 0);
    EXPECT_GT(held(25, 0), 20 * held(1100, 0)) << "the same torque on a light ship";
    EXPECT_EQ(held(25, 1100), held(1100, 0));
    EXPECT_EQ(held(1100, 25), held(25, 0));
}

TEST(wide_impulse, a_kind_of_craft_with_its_own_mass_is_launched_with_it) {
    auto n = base_numbers();
    n.missile_mass = 12000;
    n.recoil_fraction = 1000;
    n.player_mass = 512;
    for (const int own : {0, 4000, 1000}) {
        arena a(n);
        a.r.weapons.missile_mass[1] = own;
        a.at(0).at = {0, 0, 0};
        const int m = a.w.launch_missile(1, -1);
        ASSERT_GE(m, 2);
        const int weighs = own > 0 ? own / 1000 : 12;
        EXPECT_EQ(a.w.mass_of(m), weighs);
        // The ship takes back this craft's momentum, to the rounding.
        const auto v = a.w.velocity_of(a.at(m));
        EXPECT_NEAR(static_cast<double>(a.at(0).drift.y) * 512.0,
                    -static_cast<double>(v.y) * weighs, 512.0);
    }
}
