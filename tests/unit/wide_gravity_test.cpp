// Gravity in the wide world (the pack's `gravity_constant`): bodies of scenery that have a mass pull
// the ships, craft and shots near them by Newton's law, the part of the velocity below a fine unit
// is kept so that a tiny pull adds up, and a pack that gives no constant has the fight it had.
#include "games/common/combat/wide/wide_math.h"
#include "games/common/combat/wide/wide_world.h"

#include <algorithm>
#include <cmath>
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

fight_world numbers_with(int constant) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.scenery_bodies = 4;
    n.gravity_constant = constant;
    return n;
}

struct sky {
    rig r;
    wide::wide_world w;
    explicit sky(const fight_world& n) : w(r.env, n) { wide::spawn_player(w); }
    /// A body of scenery `mass` heavy and `radius` units across, at `at` (units).
    int body(int x, int y, int z, std::int32_t mass, int radius, bool solid = false) {
        wide::scenery_spec spec;
        spec.at = {x * 256, y * 256, z * 256};
        spec.radius = radius;
        spec.model = 4;
        spec.solid = solid;
        spec.mass = mass;
        return w.add_scenery(spec);
    }
    /// A ship of the enemy's at `at` (units) with `hull` as its mass, at rest.
    int ship(int x, int y, int z, int hull = 10) {
        const int n = w.allocate();
        auto& o = w.bodies[static_cast<std::size_t>(n)];
        o.set_state(0x205);
        o.model = 1;
        o.radius = 20;
        o.at = o.previous = {x * 256, y * 256, z * 256};
        o.hull = hull;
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

double velocity_x(const wide::body& o) {
    return o.drift.x + o.drift_frac.x / 65536.0;
}

} // namespace

TEST(wide_gravity, a_pack_that_gives_no_constant_has_the_fight_it_had) {
    EXPECT_EQ(fight_world{}.gravity_constant, 0);
    // (The other gravity numbers do nothing alone; a mass on the scenery is only in the hash.)
    fight_world other = numbers_with(0);
    other.gravity_feel = 7, other.gravity_reach = 5000, other.gravity_between = 1;
    sky with(other), without(numbers_with(0));
    for (auto* s : {&with, &without}) {
        s->body(0, 3000, 0, 0, 100);
        const int a = s->ship(100, 0, 0), b = s->ship(160, 0, 0);
        s->at(a).drift = {5, 7, 0};
        s->at(b).drift = {-3, 1, 2};
    }
    with.frames(300), without.frames(300);
    EXPECT_EQ(with.w.hash(), without.w.hash());
    for (const auto& o : with.w.bodies)
        EXPECT_EQ(o.drift_frac, (wide::vec{}));
    // (A mass on the scenery with no constant moves nothing.)
    sky none(numbers_with(0)), heavy(numbers_with(0));
    none.body(0, 3000, 0, 0, 100);
    heavy.body(0, 3000, 0, 1000000, 100);
    for (auto* s : {&none, &heavy})
        s->at(s->ship(100, 0, 0)).drift = {5, 7, 0};
    none.frames(100), heavy.frames(100);
    EXPECT_EQ(none.at(2).at, heavy.at(2).at);
    EXPECT_EQ(none.at(2).drift, heavy.at(2).drift);
    // (And scenery with no mass moves nothing with gravity on.)
    sky massless(numbers_with(1000));
    massless.body(0, 3000, 0, 0, 100);
    massless.at(massless.ship(100, 0, 0)).drift = {5, 7, 0};
    massless.frames(100);
    EXPECT_EQ(massless.at(2).at, none.at(2).at);
    EXPECT_EQ(massless.at(2).drift_frac, (wide::vec{}));
}

TEST(wide_gravity, a_body_falls_toward_a_mass_near_it) {
    sky s(numbers_with(1000));
    const int sun = s.body(0, 0, 0, 30000, 100);
    const int ship = s.ship(2000, 0, 0);
    s.frames(60);
    ASSERT_GE(sun, 0);
    EXPECT_LT(s.at(ship).drift.x, 0) << "(toward the mass)";
    EXPECT_EQ(s.at(ship).drift.y, 0);
    EXPECT_EQ(s.at(ship).drift.z, 0);
    EXPECT_LT(s.at(ship).at.x, 2000 * 256);
    // The acceleration is G M / r^2: 1 * 30000 / 2000^2 units a frame a frame = 1.92 fine units.
    const double expected = 1.0 * 30000 / (2000.0 * 2000.0) * 256.0 * 60.0;
    EXPECT_NEAR(-velocity_x(s.at(ship)), expected, expected * 0.03);
}

TEST(wide_gravity, a_ship_in_a_circular_orbit_keeps_its_energy_over_many_frames) {
    sky s(numbers_with(1000));
    s.body(0, 0, 0, 30000, 100);
    const int ship = s.ship(2000, 0, 0);
    // mu = G M in fine units cubed a frame squared; a circular orbit's speed is sqrt(mu / r).
    const double mu = 1.0 * 30000 * 256.0 * 256.0 * 256.0;
    const double r0 = 2000.0 * 256.0;
    const double v0 = std::sqrt(mu / r0);
    s.at(ship).drift = {0, static_cast<std::int32_t>(std::lround(v0)), 0};
    const auto energy = [&] {
        const auto& o = s.at(ship);
        const double x = o.at.x, y = o.at.y, z = o.at.z;
        const double vx = o.drift.x + o.drift_frac.x / 65536.0;
        const double vy = o.drift.y + o.drift_frac.y / 65536.0;
        const double vz = o.drift.z + o.drift_frac.z / 65536.0;
        return 0.5 * (vx * vx + vy * vy + vz * vz) - mu / std::sqrt(x * x + y * y + z * z);
    };
    const double first = energy();
    double worst = 0, nearest = 1e18, farthest = 0;
    const int period = static_cast<int>(2 * 3.14159265 * r0 / v0);
    for (int f = 0; f < 2 * period; ++f) {
        s.frames(1);
        worst = std::max(worst, std::abs((energy() - first) / first));
        const double d = std::hypot(static_cast<double>(s.at(ship).at.x), s.at(ship).at.y);
        nearest = std::min(nearest, d), farthest = std::max(farthest, d);
    }
    EXPECT_LT(worst, 0.01) << "(the energy over two orbits)";
    EXPECT_GT(nearest, r0 * 0.98) << "(it stays on its circle)";
    EXPECT_LT(farthest, r0 * 1.02);
    EXPECT_GT(period, 1000);
}

TEST(wide_gravity, a_pull_far_below_a_fine_unit_a_frame_adds_up_and_the_body_moves) {
    sky s(numbers_with(1000));
    s.body(-400000, 0, 0, 2000000000, 5000);
    const int ship = s.ship(0, 0, 0);
    // G M / r^2 with M 2e9 and r 400000 units: 0.0125 units, 3.2 fine units a frame a frame; with
    // a mass of 1e7 (below) it is 0.016 fine units, a whole fine unit of velocity in 62 frames.
    sky faint(numbers_with(1000));
    faint.body(-400000, 0, 0, 10000000, 5000);
    const int drifter = faint.ship(0, 0, 0);
    faint.frames(20);
    EXPECT_LT(std::abs(velocity_x(faint.at(drifter))), 1.0) << "(less than a fine unit by now)";
    EXPECT_NE(faint.at(drifter).drift_frac.x, 0) << "(the part below the unit is kept)";
    faint.frames(200);
    EXPECT_LT(faint.at(drifter).drift.x, 0) << "(toward the mass, with the part carried over)";
    EXPECT_EQ(faint.at(drifter).drift.y, 0);
    EXPECT_NE(faint.at(drifter).at.x, 0);
    const double per_frame = 1.0 * 10000000 / (400000.0 * 400000.0) * 256.0;
    EXPECT_NEAR(velocity_x(faint.at(drifter)), -per_frame * 220, per_frame * 220 * 0.01);
    s.frames(1);
    EXPECT_LT(s.at(ship).drift.x, 0);
}

TEST(wide_gravity, two_bodies_pull_each_other_by_equal_and_opposite_momentum) {
    fight_world n = numbers_with(1000000);
    n.gravity_between = 1;
    n.gravity_reach = 5000; // (the player's ship, which pulls too, is out of reach)
    sky s(n);
    const int a = s.ship(0, 60000, 0, 1000), b = s.ship(900, 60000, 400, 1000);
    s.frames(1);
    // (The velocity to the last sub unit, the whole fine units and the part below them together.)
    const auto exact = [](std::int32_t whole, std::int32_t part) {
        return (static_cast<std::int64_t>(whole) << 16) + part;
    };
    EXPECT_NE(s.at(a).drift.x, 0);
    EXPECT_EQ(exact(s.at(a).drift.x, s.at(a).drift_frac.x),
              -exact(s.at(b).drift.x, s.at(b).drift_frac.x));
    EXPECT_EQ(exact(s.at(a).drift.y, s.at(a).drift_frac.y),
              -exact(s.at(b).drift.y, s.at(b).drift_frac.y));
    EXPECT_EQ(exact(s.at(a).drift.z, s.at(a).drift_frac.z),
              -exact(s.at(b).drift.z, s.at(b).drift_frac.z));
    // Different masses: the lighter body moves further, and momentum is kept to the rounding of
    // the part below a fine unit.
    sky t(n);
    const int c = t.ship(0, 60000, 0, 400), d = t.ship(500, 60000, 0, 1600);
    t.frames(1);
    const double pc = 400.0 * velocity_x(t.at(c));
    const double pd = 1600.0 * velocity_x(t.at(d));
    EXPECT_GT(t.at(c).drift.x, 0);
    EXPECT_LT(t.at(d).drift.x, 0);
    EXPECT_NEAR(pc + pd, 0.0, std::abs(pc) * 1e-3);
}

TEST(wide_gravity, scenery_pulls_but_is_not_pushed) {
    fight_world n = numbers_with(1000000);
    n.gravity_between = 1;
    sky s(n);
    const int sun = s.body(0, 0, 0, 2000000000, 100);
    const int heavy = s.body(5000, 0, 0, 2000000000, 100);
    const int ship = s.ship(1000, 0, 0, 60000);
    const auto place = s.at(sun).at;
    s.frames(200);
    EXPECT_EQ(s.at(sun).at, place);
    EXPECT_EQ(s.at(sun).drift, (wide::vec{}));
    EXPECT_EQ(s.at(sun).drift_frac, (wide::vec{}));
    EXPECT_EQ(s.at(heavy).drift, (wide::vec{}));
    EXPECT_EQ(s.at(heavy).drift_frac, (wide::vec{}));
    EXPECT_NE(s.at(ship).drift, (wide::vec{})) << "(and the ship is)";
}

TEST(wide_gravity, inside_the_radius_of_a_body_the_pull_falls_instead_of_growing_without_end) {
    sky s(numbers_with(1000));
    s.body(0, 50000, 0, 2000000, 1000);
    const int edge = s.ship(1000, 50000, 0), half = s.ship(0, 50500, 0), middle = s.ship(0, 50000, 0);
    s.frames(1);
    const double at_edge = std::abs(velocity_x(s.at(edge)));
    const double at_half = std::abs(s.at(half).drift.y + s.at(half).drift_frac.y / 65536.0);
    EXPECT_GT(at_edge, 10.0);
    EXPECT_NEAR(at_half, at_edge / 2, 0.01 * at_edge);
    EXPECT_EQ(s.at(middle).drift, (wide::vec{})) << "(no pull at the very middle)";
    // (A ship a hair from the middle of a tiny body is pulled by a bounded number.)
    sky t(numbers_with(1000000));
    t.body(0, 0, 0, 2000000000, 1);
    const int close = t.ship(0, 0, 0);
    t.at(close).at = t.at(close).previous = {1, 0, 0};
    t.frames(30);
    EXPECT_LE(std::abs(static_cast<std::int64_t>(t.at(close).drift.x)), 30LL * 65536);
}

TEST(wide_gravity, a_pull_beyond_the_reach_is_skipped) {
    fight_world n = numbers_with(1000);
    n.gravity_reach = 3000;
    sky s(n);
    s.body(0, 0, 0, 30000, 100);
    const int near = s.ship(2000, 0, 0), far = s.ship(4000, 0, 0);
    s.frames(10);
    EXPECT_LT(s.at(near).drift.x, 0);
    EXPECT_EQ(s.at(far).drift, (wide::vec{}));
    EXPECT_EQ(s.at(far).drift_frac, (wide::vec{}));
}

TEST(wide_gravity, which_bodies_feel_it_is_the_packs_to_say) {
    const auto flown = [](int feel, std::uint16_t state) {
        fight_world n = numbers_with(1000);
        n.gravity_feel = feel;
        sky s(n);
        s.body(0, 0, 0, 30000, 100);
        const int i = s.ship(2000, 0, 0);
        s.at(i).set_state(state);
        s.frames(10);
        return s.at(i).drift.x;
    };
    EXPECT_LT(flown(3, 0x205), 0) << "(ships by default)";
    EXPECT_LT(flown(3, 0x203), 0) << "(craft by default)";
    EXPECT_EQ(flown(3, 0x201), 0) << "(shots not by default)";
    EXPECT_LT(flown(4, 0x201), 0);
    EXPECT_EQ(flown(4, 0x205), 0);
    EXPECT_EQ(flown(1, 0x203), 0);
    EXPECT_EQ(flown(0, 0x205), 0);
}

TEST(wide_gravity, the_same_fight_comes_out_the_same_and_the_remainder_is_in_the_hash) {
    const auto fly = [](bool between) {
        fight_world n = numbers_with(1000);
        n.gravity_between = between ? 1 : 0;
        sky s(n);
        s.body(-3000, 500, 0, 30000, 100);
        const int a = s.ship(0, 0, 0, 400), b = s.ship(40, 90, 10, 900);
        s.at(a).drift = {20, 3, 0};
        s.at(b).drift = {-2, 5, 1};
        std::vector<std::uint64_t> hashes;
        for (int f = 0; f < 500; ++f) {
            s.frames(1);
            if (f % 50 == 0)
                hashes.push_back(s.w.hash());
        }
        return hashes;
    };
    EXPECT_EQ(fly(true), fly(true));
    EXPECT_NE(fly(true), fly(false));
    sky s(numbers_with(1000));
    s.body(-400000, 0, 0, 10000000, 5000);
    const int i = s.ship(0, 0, 0);
    s.frames(5);
    const auto before = s.w.hash();
    ASSERT_NE(s.at(i).drift_frac.x, 0);
    s.at(i).drift_frac = {};
    EXPECT_NE(s.w.hash(), before);
}

TEST(wide_gravity, a_body_that_takes_a_free_place_has_no_remainder_left_in_it) {
    sky s(numbers_with(1000));
    s.body(-400000, 0, 0, 10000000, 5000);
    const int i = s.ship(0, 0, 0);
    s.frames(5);
    ASSERT_NE(s.at(i).drift_frac.x, 0);
    s.at(i).set_state(0);
    const int again = s.w.allocate();
    EXPECT_EQ(again, i);
    EXPECT_EQ(s.at(again).drift_frac, (wide::vec{}));
}

TEST(wide_gravity, the_product_and_quotient_are_worked_out_in_128_bits_and_cut_at_64) {
    EXPECT_EQ(wide::mul_div(7, 9, 4), 15u);
    EXPECT_EQ(wide::mul_div(0, 9, 4), 0u);
    // 2^51 * 2^40 / 2^42 = 2^49: the product alone is 2^91.
    EXPECT_EQ(wide::mul_div(std::uint64_t{1} << 51, std::uint64_t{1} << 40, std::uint64_t{1} << 42),
              std::uint64_t{1} << 49);
    EXPECT_EQ(wide::mul_div(~std::uint64_t{0}, ~std::uint64_t{0}, ~std::uint64_t{0} >> 1),
              ~std::uint64_t{0}) << "(cut: the quotient is about 2^65)";
    EXPECT_EQ(wide::mul_div(~std::uint64_t{0}, 3, 3), ~std::uint64_t{0});
}

TEST(wide_gravity, the_share_of_a_pull_in_64_bits_is_what_the_128_bit_product_gives) {
    // (A component of a pull: the unit vector's part, at most 2^30, times a pull of at most 2^32,
    // over 2^30; the product is below 2^62.)
    std::uint64_t state = 12345;
    const auto next = [&state] {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        return state >> 11;
    };
    const std::uint64_t most_n = std::uint64_t{1} << 30, most_pull = std::uint64_t{1} << 32;
    const std::uint64_t n_edges[] = {0, 1, 2, most_n - 1, most_n};
    const std::uint64_t pull_edges[] = {0, 1, 2, most_pull - 1, most_pull};
    for (const auto n : n_edges)
        for (const auto pull : pull_edges)
            EXPECT_EQ(wide::mul_shr30(n, pull), wide::mul_div(n, pull, most_n)) << n << " " << pull;
    for (int i = 0; i < 20000; ++i) {
        const std::uint64_t n = next() % (most_n + 1), pull = next() % (most_pull + 1);
        ASSERT_EQ(wide::mul_shr30(n, pull), wide::mul_div(n, pull, most_n)) << n << " " << pull;
    }
}

TEST(wide_gravity, a_body_put_back_at_rest_has_no_remainder_of_velocity_left_in_it) {
    sky s(numbers_with(1000));
    s.body(-400000, 0, 0, 10000000, 5000);
    s.frames(5);
    ASSERT_NE(s.at(0).drift_frac.x, 0) << "(the player's ship has gathered a remainder)";
    s.w.to_origin(0);
    EXPECT_EQ(s.at(0).drift, (wide::vec{}));
    EXPECT_EQ(s.at(0).drift_frac, (wide::vec{})) << "(at rest is at rest)";
}

TEST(wide_gravity, thrust_cancelling_a_drift_to_rest_takes_the_remainder_too) {
    fight_world n = numbers_with(1000);
    n.thrust_cancel = 800;
    sky s(n);
    s.body(-400000, 0, 0, 10000000, 5000);
    const int i = s.ship(0, 0, 0);
    s.at(i).top_speed = 100;
    s.at(i).speed = s.at(i).want_speed = 5; // (its engines are at work)
    s.at(i).drift = {40, 0, 0};
    s.at(i).drift_frac = {30000, 0, 0};
    s.frames(1);
    EXPECT_EQ(s.at(i).drift, (wide::vec{})) << "(800 fine units a frame take off 40)";
    EXPECT_EQ(s.at(i).drift_frac, (wide::vec{}));
}

TEST(wide_gravity, a_drift_cancelled_in_part_loses_its_remainder_in_proportion) {
    fight_world n = numbers_with(0);
    n.thrust_cancel = 100;
    sky s(n);
    const int i = s.ship(0, 0, 0);
    s.at(i).top_speed = 100;
    s.at(i).speed = s.at(i).want_speed = 5;
    s.at(i).drift = {400, 0, 0};
    s.at(i).drift_frac = {60000, 0, 0};
    s.frames(1);
    EXPECT_EQ(s.at(i).drift.x, 300);
    EXPECT_NEAR(s.at(i).drift_frac.x, 45000, 2) << "(three quarters of what it was)";
}

TEST(wide_gravity, the_keep_out_takes_the_inward_part_of_the_remainder_off_too) {
    sky s(numbers_with(0));
    const int ball = s.body(10000, 0, 0, 0, 100, true);
    ASSERT_GE(ball, 0);
    const int i = s.ship(10050, 0, 0);
    s.at(i).drift = {-3, 0, 0};
    s.at(i).drift_frac = {40000, 0, 0}; // (-2.39 fine units a frame in all: toward the middle)
    s.frames(1);
    EXPECT_NEAR(velocity_x(s.at(i)), 0.0, 0.001) << "(no motion toward the sphere is left)";
}

namespace {

/// What a body that coasts and one whose engines are at work gain from the same pull in 200
/// frames (fine units a frame, along x), with `through` as the pack's `gravity_through_thrust`.
struct fall_gain {
    double coasting = 0, thrusting = 0;
};

fall_gain gain_by_thrusting_ship(int through) {
    fight_world n = numbers_with(1000);
    n.thrust_cancel = 800;
    n.gravity_through_thrust = through;
    sky s(n);
    s.body(-40000, 0, 0, 2000000000, 5000);
    const int still = s.ship(0, 20000, 0), engines = s.ship(0, -20000, 0);
    s.at(engines).top_speed = 100;
    s.at(engines).speed = s.at(engines).want_speed = 5;
    s.frames(200);
    return {velocity_x(s.at(still)), velocity_x(s.at(engines))};
}

} // namespace

TEST(wide_gravity, a_ship_whose_engines_cancel_its_drift_feels_the_pull_only_if_the_pack_says) {
    const auto off = gain_by_thrusting_ship(0);
    EXPECT_LT(off.coasting, -1.0) << "(a coasting ship falls toward the body at -x)";
    EXPECT_NEAR(off.thrusting, 0.0, 0.01 * std::abs(off.coasting)) << "(today: cancelled)";
    const auto on = gain_by_thrusting_ship(1);
    EXPECT_NEAR(on.thrusting, on.coasting, 0.02 * std::abs(on.coasting));
    EXPECT_NEAR(on.coasting, off.coasting, 1e-9) << "(the coasting ship is not changed)";
}

TEST(wide_gravity, the_assisted_player_feels_the_pull_only_if_the_pack_says) {
    for (int through = 0; through < 2; ++through) {
        fight_world n = numbers_with(1000);
        n.thrust_accel = 96;
        n.gravity_through_thrust = through;
        sky s(n);
        s.body(-40000, 0, 0, 20000000, 5000); // (a pull far under the thrust)
        s.w.assist_player = true;
        s.w.player_throttle = 0;
        s.frames(200);
        const double v = velocity_x(s.at(0));
        if (through == 0)
            EXPECT_NEAR(v, 0.0, 0.05) << "(the assist holds it: today)";
        else
            EXPECT_LT(v, -1.0) << "(it falls toward the body)";
    }
}

TEST(wide_gravity, a_body_that_rests_on_a_solid_sphere_does_not_gather_a_fall_without_end) {
    fight_world n = numbers_with(1000);
    n.thrust_cancel = 800;
    n.gravity_through_thrust = 1;
    sky s(n);
    s.body(10000, 0, 0, 2000, 100, true);
    const int i = s.ship(10110, 0, 0);
    s.at(i).top_speed = 100;
    s.at(i).speed = s.at(i).want_speed = 5;
    s.frames(600);
    // (A frame's pull here is about 41 fine units; held up for 600 frames it would be 24,000.)
    EXPECT_GT(std::abs(static_cast<double>(s.at(i).fall.x)), 0.0);
    EXPECT_LT(std::abs(static_cast<double>(s.at(i).fall.x)), 100.0)
        << "(the sphere holds it up: the fall does not grow)";
}
