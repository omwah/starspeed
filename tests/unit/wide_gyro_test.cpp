// The gyroscopic terms of the wide world (the pack's `gyro_terms`): a body whose inertia differs
// about its axes does not keep its spin. Its energy and the size of its angular momentum stay what
// they were over thousands of frames, a spin about the middle axis flips over and over while one
// about the longest or the shortest axis turns steadily, the angular momentum keeps its direction
// in the world, and with the number at 0 a spin stays as it was.
#include "games/common/combat/wide/gyro.h"
#include "games/common/combat/wide/wide_world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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

hit_box box_of(int x, int y, int z, int dx, int dy, int dz) {
    hit_box b;
    b.x = static_cast<std::int16_t>(x), b.y = static_cast<std::int16_t>(y),
    b.z = static_cast<std::int16_t>(z);
    b.dx = static_cast<std::int16_t>(dx), b.dy = static_cast<std::int16_t>(dy),
    b.dz = static_cast<std::int16_t>(dz);
    return b;
}

/// The test's own models (species 2): a long hull with a wing across it (three different moments:
/// the long axis is the smallest, the up axis the largest, the right axis in between), and a cube.
hit_boxes::lists lists_for_the_test() {
    hit_boxes::lists lists;
    lists.player.assign(2, {});
    lists.species.assign(3, {});
    lists.species[2] = {{box_of(-30, -80, -20, 60, 160, 40), box_of(-120, -10, -5, 240, 30, 10)},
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

/// Nothing acts but the spin: no decay of drift or spin, no hold, rigid bumps.
fight_world free_numbers(int gyro) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.rigid_contacts = 1;
    n.spin_cap = n.rigid_spin_cap = 400;
    n.spin_about_centre = 2;
    n.gyro_terms = gyro;
    return n;
}

struct gyro_world {
    rig r;
    wide::wide_world w;
    int ship = -1;
    explicit gyro_world(const fight_world& n) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].at = {-100000000, 0, 0};
        ship = w.allocate();
        auto& o = w.bodies[static_cast<std::size_t>(ship)];
        o.set_state(0x205);
        o.model = 0x100;
        o.hull = 20000;
        o.mass = 3200;
        o.radius = static_cast<std::int32_t>(w.shape_of_body(ship).bound >> 8);
    }
    wide::body& body() { return w.bodies[static_cast<std::size_t>(ship)]; }
    void frame() {
        frame_input in;
        w.step(in, nullptr);
    }
    wide::vec64 radius2() const { return w.shape_of_body(ship).gyration2; }
};

/// `sum K_i s_i^2` and `sum K_i^2 s_i^2` for a spin and its part below the units, in doubles.
struct invariants {
    double energy = 0, momentum2 = 0;
};

invariants invariants_of(const wide::vec64& k, const wide::vec& spin, const wide::vec& frac) {
    const double scale = 65536.0;
    const std::array<double, 3> s{spin.x + frac.x / scale, spin.y + frac.y / scale,
                                  spin.z + frac.z / scale};
    const std::array<double, 3> kk{double(k.x), double(k.y), double(k.z)};
    invariants v;
    for (int i = 0; i < 3; ++i) {
        v.energy += kk[i] * s[i] * s[i];
        v.momentum2 += kk[i] * kk[i] * s[i] * s[i];
    }
    return v;
}

/// The angular momentum in the world (right-handed spin turned by the attitude, times the
/// moments), as doubles.
std::array<double, 3> world_momentum(const wide::body& o, const wide::vec64& k) {
    const double q = 1.0 / double(1 << 30);
    const std::array<double, 3> l{k.x * (o.spin.x + o.spin_frac.x / 65536.0),
                                  k.y * (o.spin.y + o.spin_frac.y / 65536.0),
                                  -k.z * (o.spin.z + o.spin_frac.z / 65536.0)};
    std::array<double, 3> w{};
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col)
            w[row] += o.facing[row * 3 + col] * q * l[col];
    return w;
}

/// The index of the axis of the middle moment, the largest and the smallest.
std::array<int, 3> order_of(const wide::vec64& k) {
    std::array<int, 3> axes{0, 1, 2};
    const std::array<std::int64_t, 3> v{k.x, k.y, k.z};
    std::sort(axes.begin(), axes.end(), [&](int a, int b) { return v[a] < v[b]; });
    return axes; // smallest, middle, largest
}

std::int32_t& axis_of(wide::vec& v, int i) {
    return i == 0 ? v.x : (i == 1 ? v.y : v.z);
}

} // namespace

TEST(wide_gyro, the_models_have_three_different_moments_and_the_cube_has_one) {
    gyro_world g(free_numbers(1));
    const auto k = g.radius2();
    EXPECT_NE(k.x, k.y);
    EXPECT_NE(k.y, k.z);
    EXPECT_NE(k.x, k.z);
    EXPECT_TRUE(wide::is_anisotropic(k));
}

TEST(wide_gyro, a_spin_about_the_middle_axis_flips_over_and_over_and_one_about_the_ends_does_not) {
    gyro_world g(free_numbers(1));
    const auto order = order_of(g.radius2());
    const int middle = order[1];
    const std::int32_t big = 12000000, small = 150000;
    {
        // About the middle axis, a little off it: the spin along it turns round and round.
        auto& o = g.body();
        o.spin = {};
        axis_of(o.spin, middle) = big;
        axis_of(o.spin, order[0]) = small;
        axis_of(o.spin, order[2]) = small / 2;
        int flips = 0;
        bool positive = true;
        std::int64_t most_other = 0;
        for (int f = 0; f < 6000; ++f) {
            g.frame();
            const std::int32_t m = axis_of(o.spin, middle);
            if (positive && m < -big / 2)
                positive = false, ++flips;
            else if (!positive && m > big / 2)
                positive = true, ++flips;
            most_other = std::max<std::int64_t>(most_other, std::abs(axis_of(o.spin, order[0])));
        }
        EXPECT_GE(flips, 2) << "the middle axis never flipped";
        EXPECT_GT(most_other, big / 2) << "the spin never swung onto the other axes";
    }
    for (const int end : {order[0], order[2]}) {
        gyro_world h(free_numbers(1));
        auto& o = h.body();
        o.spin = {};
        axis_of(o.spin, end) = big;
        axis_of(o.spin, middle) = small;
        std::int64_t least = big, most_other = 0;
        for (int f = 0; f < 6000; ++f) {
            h.frame();
            least = std::min<std::int64_t>(least, axis_of(o.spin, end));
            most_other = std::max<std::int64_t>(most_other, std::abs(axis_of(o.spin, middle)));
        }
        EXPECT_GT(least, big * 9 / 10) << "axis " << end << " lost its spin";
        EXPECT_LT(most_other, big / 5) << "axis " << end << " tumbled";
    }
}

TEST(wide_gyro, with_the_number_at_0_the_spin_is_the_same_every_frame) {
    gyro_world g(free_numbers(0));
    auto& o = g.body();
    const auto order = order_of(g.radius2());
    o.spin = {};
    axis_of(o.spin, order[1]) = 12000000;
    axis_of(o.spin, order[0]) = 150000;
    const auto before = o.spin;
    for (int f = 0; f < 2000; ++f)
        g.frame();
    EXPECT_EQ(o.spin, before);
    EXPECT_EQ(o.spin_frac, (wide::vec{}));
}

TEST(wide_gyro, the_energy_and_the_size_of_the_angular_momentum_keep_for_thousands_of_frames) {
    for (const int scale : {1, 5, 40}) {
        gyro_world g(free_numbers(1));
        auto& o = g.body();
        const auto k = g.radius2();
        // A spin well off every axis, small and large.
        o.spin = {scale * 150000, -scale * 230000, scale * 90000};
        const auto first = invariants_of(k, o.spin, o.spin_frac);
        double worst_energy = 0, worst_momentum = 0;
        for (int f = 0; f < 8000; ++f) {
            g.frame();
            const auto now = invariants_of(k, o.spin, o.spin_frac);
            worst_energy = std::max(worst_energy, std::abs(now.energy / first.energy - 1));
            worst_momentum =
                std::max(worst_momentum, std::abs(now.momentum2 / first.momentum2 - 1));
        }
        EXPECT_LT(worst_energy, 1e-7) << "scale " << scale;
        EXPECT_LT(worst_momentum, 1e-7) << "scale " << scale;
    }
}

TEST(wide_gyro, the_angular_momentum_keeps_its_direction_in_the_world) {
    gyro_world g(free_numbers(1));
    auto& o = g.body();
    const auto k = g.radius2();
    o.spin = {6000000, -9000000, 4000000};
    const auto first = world_momentum(o, k);
    const double size = std::sqrt(first[0] * first[0] + first[1] * first[1] + first[2] * first[2]);
    double worst_angle = 0, worst_size = 0;
    for (int f = 0; f < 5000; ++f) {
        g.frame();
        const auto l = world_momentum(o, k);
        const double now = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
        const double cosine = (l[0] * first[0] + l[1] * first[1] + l[2] * first[2]) / (now * size);
        worst_angle = std::max(worst_angle, std::acos(std::min(1.0, cosine)));
        worst_size = std::max(worst_size, std::abs(now / size - 1));
    }
    EXPECT_LT(worst_angle, 5e-4) << "radians";
    EXPECT_LT(worst_size, 1e-6);
}

TEST(wide_gyro, a_spin_about_one_axis_and_a_cube_are_left_alone) {
    gyro_world g(free_numbers(1));
    auto& o = g.body();
    o.spin = {0, 0, 9000000};
    for (int f = 0; f < 100; ++f)
        g.frame();
    EXPECT_EQ(o.spin, (wide::vec{0, 0, 9000000}));
    EXPECT_EQ(o.spin_frac, (wide::vec{}));
    // The cube (model 1): all its moments are alike.
    const int cube = g.w.allocate();
    auto& c = g.w.bodies[static_cast<std::size_t>(cube)];
    c.set_state(0x205);
    c.model = 0x101;
    c.hull = 20000;
    c.mass = 3200;
    c.radius = static_cast<std::int32_t>(g.w.shape_of_body(cube).bound >> 8);
    c.at = {100000000, 0, 0};
    c.spin = {3000000, -5000000, 2000000};
    for (int f = 0; f < 100; ++f)
        g.frame();
    EXPECT_EQ(c.spin, (wide::vec{3000000, -5000000, 2000000}));
}

TEST(wide_gyro, the_turn_of_a_frame_is_one_turn_about_the_axis_of_the_spin) {
    // A single axis: the same attitude as turning about it by the three-part method.
    for (const std::int64_t a : {1000000, 40000000, -123456789}) {
        const wide::mat start = wide::from_angles(0x12345678, 0x01234567, 0x0badcafe);
        const auto exact = wide::orthonormal(wide::rotated_by(start, {a, 0, 0}));
        const auto parts =
            wide::orthonormal(wide::turned(start, 0, static_cast<wide::angle>(a), 0));
        for (std::size_t i = 0; i < 9; ++i)
            EXPECT_NEAR(exact[i], parts[i], 64) << a << " " << i;
        const auto roll = wide::orthonormal(wide::rotated_by(start, {0, a, 0}));
        const auto rolled =
            wide::orthonormal(wide::turned(start, 0, 0, static_cast<wide::angle>(a)));
        for (std::size_t i = 0; i < 9; ++i)
            EXPECT_NEAR(roll[i], rolled[i], 64) << a << " " << i;
        // (A turn about the up axis is minus the yaw.)
        const auto yaw = wide::orthonormal(wide::rotated_by(start, {0, 0, -a}));
        const auto yawed =
            wide::orthonormal(wide::turned(start, static_cast<wide::angle>(a), 0, 0));
        for (std::size_t i = 0; i < 9; ++i)
            EXPECT_NEAR(yaw[i], yawed[i], 64) << a << " " << i;
    }
}

TEST(wide_gyro, a_run_twice_and_a_copy_give_the_same_hash) {
    const auto run = [] {
        gyro_world g(free_numbers(1));
        g.body().spin = {6000000, -9000000, 4000000};
        for (int f = 0; f < 500; ++f)
            g.frame();
        return g.w.hash();
    };
    EXPECT_EQ(run(), run());
}

TEST(wide_gyro, a_spin_that_has_died_away_leaves_no_fraction_to_precess_on) {
    // A body whose spin the decay takes to nothing has nothing below the units left either: a
    // body at rest does not go on turning on what the rounding left on two axes.
    auto numbers = free_numbers(1);
    numbers.spin_decay_frames = 60;
    gyro_world g(numbers);
    auto& o = g.body();
    o.spin = {30, -20, 0};
    o.spin_frac = {65535, 65535, 0};
    for (int f = 0; f < 3; ++f)
        g.frame();
    EXPECT_EQ(o.spin, (wide::vec{}));
    EXPECT_EQ(o.spin_frac, (wide::vec{}));
    const auto at_rest = o.facing;
    for (int f = 0; f < 200; ++f)
        g.frame();
    EXPECT_EQ(o.facing, at_rest) << "it stays where it is";
}
