#include "games/common/combat/combat.h"
#include "games/common/combat/wide/wide_math.h"
#include "games/common/flight/attitude.h"
#include "games/common/flight/flight_math.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/space3d/trig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <numbers>
#include <vector>

using namespace starspeed::games;
namespace wide = starspeed::games::combat::wide;

namespace {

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
    std::int64_t between(std::int64_t lo, std::int64_t hi) {
        return lo + static_cast<std::int64_t>(next() % static_cast<std::uint64_t>(hi - lo + 1));
    }
};

using real = long double;
constexpr real pi = std::numbers::pi_v<long double>;

/// How far two angles (2^32 to the turn) are apart, round the circle.
std::int64_t apart(std::uint32_t a, std::uint32_t b) {
    const auto d = static_cast<std::int32_t>(a - b);
    return d < 0 ? -static_cast<std::int64_t>(d) : d;
}

/// The Q30 matrix's entries as real numbers.
std::array<real, 9> reals(const wide::mat& m) {
    std::array<real, 9> out{};
    for (std::size_t i = 0; i < 9; ++i)
        out[i] = static_cast<real>(m[i]) / static_cast<real>(wide::one);
    return out;
}

/// The largest of |M * M^T - I|, in Q30 units.
std::int64_t orthonormal_error(const wide::mat& m) {
    std::int64_t worst = 0;
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c) {
            std::int64_t sum = 0;
            for (std::size_t k = 0; k < 3; ++k)
                sum += static_cast<std::int64_t>(m[r * 3 + k]) * m[c * 3 + k];
            const std::int64_t want = r == c ? (std::int64_t{1} << 60) : 0;
            worst = std::max(worst, std::abs((sum - want) >> 30));
        }
    return worst;
}

/// How the flat world's own tables turn a 16-bit angle into what the tests compare with.
struct flat_world {
    flight::flight_math math;
    space3d::trig trig;
    static flat_world make() {
        const auto tables = space3d::computed_trig_tables();
        return {flight::flight_math(space3d::computed_sine_table()),
                space3d::trig(tables.tables, tables.octants)};
    }
};

std::uint64_t fnv(std::uint64_t h, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        h ^= (v >> (8 * i)) & 0xFF;
        h *= 0x100000001B3ull;
    }
    return h;
}

} // namespace

TEST(wide_math, the_square_root_is_exact_for_every_number_below_two_to_the_24th) {
    for (std::uint64_t n = 0; n < (std::uint64_t{1} << 24); ++n) {
        const auto r = wide::isqrt64(n);
        ASSERT_LE(r * r, n) << n;
        ASSERT_GT((r + 1) * (r + 1), n) << n;
    }
}

TEST(wide_math, the_square_root_is_exact_at_the_edges_of_every_power_of_two) {
    const auto exact = [](std::uint64_t n) {
        const auto r = wide::isqrt64(n);
        EXPECT_LE(r * r, n) << n;
        EXPECT_TRUE(r == 0xFFFFFFFFull || (r + 1) * (r + 1) > n) << n;
    };
    for (int k = 0; k < 64; ++k) {
        const std::uint64_t p = std::uint64_t{1} << k;
        exact(p - 1);
        exact(p);
        if (k < 63)
            exact(p + 1);
    }
    EXPECT_EQ(wide::isqrt64(~std::uint64_t{0}), 0xFFFFFFFFull);
    EXPECT_EQ(wide::isqrt64(0), 0u);
    EXPECT_EQ(wide::isqrt64(1), 1u);
    EXPECT_EQ(wide::isqrt64(3), 1u);
    EXPECT_EQ(wide::isqrt64(4), 2u);
    // Squares and the numbers on either side of them.
    for (std::uint64_t r : {std::uint64_t{65535}, std::uint64_t{65536}, std::uint64_t{0x7FFFFFFF},
                            std::uint64_t{0xFFFFFFFE}, std::uint64_t{0xFFFFFFFF}}) {
        EXPECT_EQ(wide::isqrt64(r * r), r);
        EXPECT_EQ(wide::isqrt64(r * r - 1), r - 1);
        if (r != 0xFFFFFFFFull) {
            EXPECT_EQ(wide::isqrt64(r * r + 2 * r), r);
        }
    }
}

TEST(wide_math, the_square_root_of_a_million_seeded_numbers_is_exact) {
    rng gen(0x5EED0001);
    for (int i = 0; i < 1'000'000; ++i) {
        const std::uint64_t n = gen.next() >> (gen.next() % 64);
        const auto r = wide::isqrt64(n);
        ASSERT_LE(r * r, n) << n;
        ASSERT_TRUE(r == 0xFFFFFFFFull || (r + 1) * (r + 1) > n) << n;
    }
}

TEST(wide_math, the_sine_table_is_within_one_unit_of_the_true_sine_at_its_entries) {
    // (At a multiple of 2^18 the interpolation has nothing to add: this reads the table itself.)
    std::int64_t worst = 0;
    for (std::uint32_t i = 0; i <= 4096; ++i) {
        const real want =
            std::sin(pi / 2 * static_cast<real>(i) / 4096) * static_cast<real>(wide::one);
        const real got = static_cast<real>(wide::sin30(i << 18));
        worst = std::max(worst, static_cast<std::int64_t>(std::abs(got - want) * 1000));
    }
    EXPECT_LE(worst, 1000) << "worst error in thousandths of a unit";
}

TEST(wide_math, the_sine_in_between_the_entries_stays_within_two_units_and_the_squares_add_up) {
    rng gen(0x5EED0002);
    real worst_sine = 0, worst_cos = 0;
    std::int64_t worst_square = 0;
    for (int i = 0; i < 1'000'000; ++i) {
        const auto a = static_cast<std::uint32_t>(gen.next());
        const real turn = 2 * pi * static_cast<real>(a) / 4294967296.0L;
        const real s = static_cast<real>(wide::sin30(a)), c = static_cast<real>(wide::cos30(a));
        worst_sine =
            std::max(worst_sine, std::abs(s - std::sin(turn) * static_cast<real>(wide::one)));
        worst_cos =
            std::max(worst_cos, std::abs(c - std::cos(turn) * static_cast<real>(wide::one)));
        const std::int64_t si = wide::sin30(a), co = wide::cos30(a);
        worst_square =
            std::max(worst_square, std::abs((si * si + co * co) / wide::one - wide::one));
    }
    RecordProperty("worst_sine_error_thousandths", static_cast<int>(worst_sine * 1000));
    EXPECT_LE(worst_sine, 2.0L);
    EXPECT_LE(worst_cos, 2.0L);
    EXPECT_LE(worst_square, 4);
}

TEST(wide_math, the_sine_is_exact_on_the_axes_and_odd_and_symmetric) {
    EXPECT_EQ(wide::sin30(0), 0);
    EXPECT_EQ(wide::sin30(1u << 30), wide::one);
    EXPECT_EQ(wide::sin30(1u << 31), 0);
    EXPECT_EQ(wide::sin30(3u << 30), -wide::one);
    EXPECT_EQ(wide::cos30(0), wide::one);
    EXPECT_EQ(wide::cos30(1u << 30), 0);
    EXPECT_EQ(wide::cos30(1u << 31), -wide::one);
    EXPECT_EQ(wide::cos30(3u << 30), 0);
    rng gen(0x5EED0003);
    for (int i = 0; i < 10000; ++i) {
        const auto a = static_cast<std::uint32_t>(gen.next());
        EXPECT_EQ(wide::sin30(a + (1u << 31)), -wide::sin30(a));
        EXPECT_EQ(wide::sin30(0u - a), -wide::sin30(a));
    }
}

TEST(wide_math, the_arctangent_is_within_four_units_over_a_million_seeded_points) {
    rng gen(0x5EED0004);
    std::int64_t worst = 0;
    for (int i = 0; i < 1'000'000; ++i) {
        const int bits = static_cast<int>(gen.next() % 62) + 1;
        const std::int64_t span = (std::int64_t{1} << bits) - 1;
        const std::int64_t x = gen.between(-span, span), y = gen.between(-span, span);
        if (x == 0 && y == 0)
            continue;
        const real turns =
            std::atan2(static_cast<real>(x), static_cast<real>(y)) / (2 * pi) * 4294967296.0L;
        const auto want =
            static_cast<std::uint32_t>(static_cast<std::int64_t>(std::llround(turns)));
        worst = std::max(worst, apart(wide::atan2_turn(y, x), want));
    }
    RecordProperty("worst_arctangent_error_units", static_cast<int>(worst));
    EXPECT_LE(worst, 4);
}

TEST(wide_math, the_arctangent_is_right_on_every_axis_and_diagonal_at_every_scale) {
    EXPECT_EQ(wide::atan2_turn(0, 0), 0u);
    for (int k = 0; k < 62; ++k) {
        const std::int64_t n = std::int64_t{1} << k;
        EXPECT_LE(apart(wide::atan2_turn(n, 0), 0u), 4) << k;
        EXPECT_LE(apart(wide::atan2_turn(0, n), 1u << 30), 4) << k;
        EXPECT_LE(apart(wide::atan2_turn(-n, 0), 1u << 31), 4) << k;
        EXPECT_LE(apart(wide::atan2_turn(0, -n), 3u << 30), 4) << k;
        EXPECT_LE(apart(wide::atan2_turn(n, n), 1u << 29), 4) << k;
        EXPECT_LE(apart(wide::atan2_turn(-n, n), 3u << 29), 4) << k;
        EXPECT_LE(apart(wide::atan2_turn(-n, -n), 5u << 29), 4) << k;
        EXPECT_LE(apart(wide::atan2_turn(n, -n), 7u << 29), 4) << k;
    }
}

TEST(wide_math, the_arctangent_agrees_with_the_flat_worlds_headings_in_their_own_units) {
    const auto world = flat_world::make();
    rng gen(0x5EED0005);
    for (int i = 0; i < 10000; ++i) {
        const auto x = static_cast<std::int16_t>(gen.between(-2000, 2000)),
                   y = static_cast<std::int16_t>(gen.between(-2000, 2000));
        if (x == 0 && y == 0)
            continue;
        const auto flat = static_cast<std::uint16_t>(flight::flight_math::heading_to(x, y));
        const auto here = static_cast<std::uint16_t>((wide::atan2_turn(y, x) + 0x8000) >> 16);
        // (The flat world's is a rational approximation, good to a few units of its own 16 bits.)
        EXPECT_LE(
            apart(static_cast<std::uint32_t>(flat) << 16, static_cast<std::uint32_t>(here) << 16) >>
                16,
            160)
            << x << " " << y;
    }
}

TEST(wide_math, products_round_to_the_nearest_with_halves_away_from_zero) {
    const std::int64_t half = std::int64_t{1} << 29;
    EXPECT_EQ(wide::mul30(wide::one, wide::one), wide::one);
    EXPECT_EQ(wide::mul30(1, half), 1);
    EXPECT_EQ(wide::mul30(-1, half), -1);
    EXPECT_EQ(wide::mul30(1, half - 1), 0);
    EXPECT_EQ(wide::mul30(-1, half - 1), 0);
    EXPECT_EQ(wide::mul30(3, half), 2);
    EXPECT_EQ(wide::mul30(-3, half), -2);
    EXPECT_EQ(wide::mul30(-5, -half), 3);
    EXPECT_EQ(wide::mul30(std::int64_t{1} << 31, std::int64_t{1} << 30), std::int64_t{1} << 31);
}

TEST(wide_math, lengths_and_unit_vectors_are_exact_where_they_can_be) {
    EXPECT_EQ(wide::length({3, 4, 0}), 5);
    EXPECT_EQ(wide::length({0, 0, 0}), 0);
    EXPECT_EQ(wide::length({-12, 84, 13}), 85);
    EXPECT_EQ(wide::length({std::int64_t{1} << 31, 0, 0}), std::int64_t{1} << 31);
    // Beyond 2^31 it is good to a part in 2^31 and never over.
    const std::int64_t big = std::int64_t{3} << 40;
    const auto l = wide::length({big, 4 * (big / 3), 0});
    EXPECT_LE(l, 5 * (big / 3));
    EXPECT_GE(l, 5 * (big / 3) - (std::int64_t{5} << 12));
    EXPECT_EQ(wide::unit30({0, 0, 0}), wide::vec{});
    EXPECT_EQ(wide::unit30({0, 7, 0}), (wide::vec{0, wide::one, 0}));
    EXPECT_EQ(wide::unit30({0, 0, -90000}), (wide::vec{0, 0, -wide::one}));
    const auto u = wide::unit30({3, 4, 0});
    EXPECT_EQ(u.x, 644245094);
    EXPECT_EQ(u.y, 858993459);
    rng gen(0x5EED0006);
    for (int i = 0; i < 10000; ++i) {
        const wide::vec64 v{gen.between(-(std::int64_t{1} << 31), std::int64_t{1} << 31),
                            gen.between(-(std::int64_t{1} << 31), std::int64_t{1} << 31),
                            gen.between(-(std::int64_t{1} << 31), std::int64_t{1} << 31)};
        const auto n = wide::unit30(v);
        const std::int64_t sq = static_cast<std::int64_t>(n.x) * n.x +
                                static_cast<std::int64_t>(n.y) * n.y +
                                static_cast<std::int64_t>(n.z) * n.z;
        EXPECT_LE(std::abs((sq >> 30) - wide::one), 4);
    }
}

TEST(wide_math, rotating_and_unrotating_are_inverse_to_a_unit_or_two) {
    rng gen(0x5EED0007);
    for (int i = 0; i < 10000; ++i) {
        const auto m = wide::from_angles(static_cast<std::uint32_t>(gen.next()),
                                         static_cast<std::uint32_t>(gen.next()),
                                         static_cast<std::uint32_t>(gen.next()));
        const wide::vec64 p{gen.between(-1'000'000'000, 1'000'000'000),
                            gen.between(-1'000'000'000, 1'000'000'000),
                            gen.between(-1'000'000'000, 1'000'000'000)};
        const auto back = wide::unrotate(m, wide::rotate(m, p));
        // (Within the matrix's own error, 2^-29, of the point's size: a few units for a point this
        // far out.)
        EXPECT_LE(std::abs(back.x - p.x), 10);
        EXPECT_LE(std::abs(back.y - p.y), 10);
        EXPECT_LE(std::abs(back.z - p.z), 10);
    }
}

TEST(wide_math, a_body_at_a_flat_worlds_angles_looks_the_way_the_flat_world_moves) {
    rng gen(0x5EED0008);
    real worst = 0;
    for (int i = 0; i < 10000; ++i) {
        const auto h = static_cast<std::uint16_t>(gen.next()),
                   p = static_cast<std::uint16_t>(gen.next()),
                   r = static_cast<std::uint16_t>(gen.next());
        const auto m = reals(wide::from_angles(static_cast<std::uint32_t>(h) << 16,
                                               static_cast<std::uint32_t>(p) << 16,
                                               static_cast<std::uint32_t>(r) << 16));
        const real th = 2 * pi * h / 65536.0L, tp = 2 * pi * p / 65536.0L;
        // The flat world moves a body by (sin h cos p, cos h cos p, sin p); that is the ahead
        // column.
        const real want[3] = {std::sin(th) * std::cos(tp), std::cos(th) * std::cos(tp),
                              std::sin(tp)};
        for (std::size_t k = 0; k < 3; ++k)
            worst = std::max(worst, std::abs(m[k * 3 + 1] - want[k]));
    }
    EXPECT_LT(worst, 1.0L / 4096);
}

TEST(wide_math, a_body_at_a_flat_worlds_angles_is_seen_as_the_flat_worlds_camera_sees_it) {
    const auto world = flat_world::make();
    rng gen(0x5EED0009);
    // The flat world's matrix has its rows and columns in the order east, up, ahead; this one has
    // right, ahead, up.
    constexpr std::size_t order[3] = {0, 2, 1};
    int worst = 0;
    for (int i = 0; i < 10000; ++i) {
        const auto h = static_cast<std::uint16_t>(gen.next()),
                   p = static_cast<std::uint16_t>(gen.next()),
                   r = static_cast<std::uint16_t>(gen.next());
        const auto m = wide::from_angles(static_cast<std::uint32_t>(h) << 16,
                                         static_cast<std::uint32_t>(p) << 16,
                                         static_cast<std::uint32_t>(r) << 16);
        const auto flat = flight::matrix_from_angles(
            world.math, h, static_cast<std::uint16_t>(0 - p), static_cast<std::uint16_t>(0 - r));
        for (std::size_t row = 0; row < 3; ++row)
            for (std::size_t col = 0; col < 3; ++col) {
                const std::int32_t mine = m[order[row] * 3 + order[col]] >> 15;
                worst = std::max(worst, std::abs(mine - static_cast<int>(flat[row * 3 + col])));
            }
    }
    RecordProperty("worst_camera_difference_lsb", worst);
    EXPECT_LE(worst, 12); // (the flat world's own table is the coarser: 11 is the most seen)
}

TEST(wide_math, a_point_falls_in_the_same_hit_box_as_the_flat_world_says) {
    const auto world = flat_world::make();
    const std::array<combat::hit_box, 2> boxes{combat::hit_box{-30, -50, -10, 60, 100, 20},
                                               combat::hit_box{20, 10, 5, 15, 15, 40}};
    rng gen(0x5EED000A);
    int tried = 0, inside = 0;
    for (int i = 0; i < 10000; ++i) {
        combat::object body;
        body.heading = static_cast<std::uint16_t>(gen.next());
        body.pitch = static_cast<std::uint16_t>(gen.next());
        body.roll = static_cast<std::uint16_t>(gen.next());
        combat::object probe;
        probe.x = static_cast<std::int16_t>(gen.between(-80, 80));
        probe.y = static_cast<std::int16_t>(gen.between(-80, 80));
        probe.z = static_cast<std::int16_t>(gen.between(-80, 80));
        const auto m = wide::from_angles(static_cast<std::uint32_t>(body.heading) << 16,
                                         static_cast<std::uint32_t>(body.pitch) << 16,
                                         static_cast<std::uint32_t>(body.roll) << 16);
        const auto local = wide::unrotate(m, {probe.x * 256LL, probe.y * 256LL, probe.z * 256LL});
        const real at[3] = {static_cast<real>(local.x) / 256, static_cast<real>(local.y) / 256,
                            static_cast<real>(local.z) / 256};
        // Leave out the points a unit or two from a face: the flat world's own 16-bit rounding may
        // go either way there.
        bool near_face = false, in_any = false;
        for (const auto& b : boxes) {
            const real lo[3] = {static_cast<real>(b.x), static_cast<real>(b.y),
                                static_cast<real>(b.z)};
            const real hi[3] = {lo[0] + b.dx, lo[1] + b.dy, lo[2] + b.dz};
            bool in = true;
            for (std::size_t k = 0; k < 3; ++k) {
                near_face = near_face || std::abs(at[k] - lo[k]) < 2 || std::abs(at[k] - hi[k]) < 2;
                in = in && lo[k] <= at[k] && at[k] <= hi[k];
            }
            in_any = in_any || in;
        }
        if (near_face)
            continue;
        ++tried;
        inside += in_any ? 1 : 0;
        EXPECT_EQ(combat::touches(world.math, world.trig, probe, body, boxes, false), in_any)
            << body.heading << " " << body.pitch << " " << body.roll << " at " << probe.x << " "
            << probe.y << " " << probe.z;
    }
    EXPECT_GT(tried, 4000);
    EXPECT_GT(inside, 100);
}

TEST(wide_math, one_axis_turns_agree_with_the_angles_they_make) {
    rng gen(0x5EED000B);
    for (int i = 0; i < 1000; ++i) {
        const auto a = static_cast<std::uint32_t>(gen.next());
        const auto yaw = wide::turned(wide::identity(), a, 0, 0),
                   heading = wide::from_angles(a, 0, 0);
        const auto pitch = wide::turned(wide::identity(), 0, a, 0), up = wide::from_angles(0, a, 0);
        const auto roll = wide::turned(wide::identity(), 0, 0, a), tip = wide::from_angles(0, 0, a);
        for (std::size_t k = 0; k < 9; ++k) {
            EXPECT_LE(std::abs(yaw[k] - heading[k]), 4);
            EXPECT_LE(std::abs(pitch[k] - up[k]), 4);
            EXPECT_LE(std::abs(roll[k] - tip[k]), 4);
        }
    }
    // A turn to the right brings the right side round to face where ahead was behind: ahead goes
    // toward +x.
    const auto quarter = wide::turned(wide::identity(), 1u << 30, 0, 0);
    EXPECT_EQ(quarter[1], wide::one);
    EXPECT_EQ(quarter[3], -wide::one);
}

TEST(wide_math, the_three_angles_come_back_from_a_matrix) {
    rng gen(0x5EED000C);
    for (int i = 0; i < 10000; ++i) {
        const auto h = static_cast<std::uint32_t>(gen.next());
        const auto p = static_cast<std::uint32_t>(
            gen.between(-(std::int64_t{1} << 30) * 94 / 100, (std::int64_t{1} << 30) * 94 / 100));
        const auto r = static_cast<std::uint32_t>(gen.next());
        const auto m = wide::from_angles(h, p, r);
        wide::angle h2, p2, r2;
        wide::angles_of(m, h2, p2, r2);
        // (Near straight up the heading and roll lean on a small part of the matrix: allow for its
        // rounding.)
        EXPECT_LE(apart(h, h2), 400);
        EXPECT_LE(apart(p, p2), 40);
        EXPECT_LE(apart(r, r2), 400);
        EXPECT_LE(orthonormal_error(m), 16);
    }
    // Straight up: the roll is nothing and the heading is kept.
    wide::angle h, p, r;
    wide::angles_of(wide::from_angles(0x20000000u, 1u << 30, 0), h, p, r);
    EXPECT_LE(apart(h, 0x20000000u), 8);
    EXPECT_EQ(p, 1u << 30);
    EXPECT_EQ(r, 0u);
    wide::angles_of(wide::from_angles(0x20000000u, 3u << 30, 0), h, p, r);
    EXPECT_LE(apart(h, 0x20000000u), 8);
    EXPECT_EQ(p, 3u << 30);
}

TEST(wide_math, a_matrix_stays_a_rotation_through_a_hundred_thousand_random_turns) {
    rng gen(0x5EED000D);
    wide::mat m = wide::from_angles(0x12345678u, 0x0F000000u, 0x00ABCDEFu);
    std::int64_t worst = 0;
    for (int i = 0; i < 100000; ++i) {
        const auto angle = [&]() {
            return gen.next() % 4 == 0
                       ? 0u
                       : static_cast<std::uint32_t>(gen.between(-(1 << 24), 1 << 24));
        };
        m = wide::orthonormal(wide::turned(m, angle(), angle(), angle()));
        worst = std::max(worst, orthonormal_error(m));
    }
    RecordProperty("worst_orthonormal_error", static_cast<int>(worst));
    EXPECT_LE(worst, 1 << 10);
    // The right, ahead and up columns keep their handedness: up = right x ahead.
    const auto cross_z = wide::mul30(m[0], m[4]) - wide::mul30(m[3], m[1]);
    EXPECT_LE(std::abs(cross_z - m[8]), 16);
}

TEST(wide_math, the_orthonormal_matrix_of_one_that_has_drifted_is_a_rotation) {
    wide::mat m = wide::from_angles(0x30000000u, 0x05000000u, 0x01000000u);
    for (auto& v : m)
        v += (v & 1) ? 5000 : -3000;
    EXPECT_GT(orthonormal_error(m), 1 << 10);
    EXPECT_LE(orthonormal_error(wide::orthonormal(m)), 16);
    // Two columns on a line: still a rotation comes out.
    wide::mat flat = {wide::one, wide::one, 0, 0, 0, 0, 0, 0, 0};
    EXPECT_LE(orthonormal_error(wide::orthonormal(flat)), 16);
}

TEST(wide_math, a_thousand_operations_come_out_as_they_did_when_written_down) {
    // Every compiler and machine must come to the same number: this is the check that none of them
    // differs.
    rng gen(0x5EED000E);
    std::uint64_t h = 0xCBF29CE484222325ull;
    wide::mat m = wide::identity();
    for (int i = 0; i < 1000; ++i) {
        const auto a = static_cast<std::uint32_t>(gen.next());
        const auto b = static_cast<std::uint32_t>(gen.next());
        const std::int64_t x = gen.between(-(std::int64_t{1} << 40), std::int64_t{1} << 40),
                           y = gen.between(-(std::int64_t{1} << 40), std::int64_t{1} << 40),
                           z = gen.between(-(std::int64_t{1} << 40), std::int64_t{1} << 40);
        switch (i % 10) {
        case 0:
            h = fnv(h, wide::isqrt64(gen.next()));
            break;
        case 1:
            h = fnv(h, static_cast<std::uint32_t>(wide::sin30(a)));
            break;
        case 2:
            h = fnv(h, static_cast<std::uint32_t>(wide::cos30(a)));
            break;
        case 3:
            h = fnv(h, wide::atan2_turn(y, x));
            break;
        case 4:
            h = fnv(h, static_cast<std::uint64_t>(wide::mul30(x >> 12, y >> 12)));
            break;
        case 5:
            h = fnv(h, static_cast<std::uint64_t>(wide::length({x, y, z})));
            break;
        case 6: {
            const auto u = wide::unit30({x, y, z});
            h = fnv(fnv(fnv(h, static_cast<std::uint32_t>(u.x)), static_cast<std::uint32_t>(u.y)),
                    static_cast<std::uint32_t>(u.z));
            break;
        }
        case 7: {
            m = wide::orthonormal(wide::turned(m, a >> 8, b >> 8, (a ^ b) >> 8));
            for (auto v : m)
                h = fnv(h, static_cast<std::uint32_t>(v));
            break;
        }
        case 8: {
            const auto r = wide::rotate(m, {x >> 12, y >> 12, z >> 12});
            const auto back = wide::unrotate(m, r);
            for (auto v : {r.x, r.y, r.z, back.x, back.y, back.z})
                h = fnv(h, static_cast<std::uint64_t>(v));
            break;
        }
        default: {
            wide::angle ha, pa, ra;
            wide::angles_of(wide::from_angles(a, b >> 2, a ^ b), ha, pa, ra);
            h = fnv(fnv(fnv(h, ha), pa), ra);
            break;
        }
        }
    }
    EXPECT_EQ(h, 10499526281830753390ull);
}

TEST(wide_math, a_length_too_big_to_hold_is_cut_and_one_that_fits_is_good) {
    constexpr std::int64_t top = std::numeric_limits<std::int64_t>::max();
    // All three components at 2^62 / sqrt(3) make a length of about 2^62 * 1.0: it fits.
    const std::int64_t edge = (std::int64_t{1} << 62) / 1732 * 1000;
    const auto fits = wide::length({edge, edge, edge});
    EXPECT_NEAR(static_cast<double>(fits), std::ldexp(1.0, 62), std::ldexp(1.0, 48));
    // Past the range, the length is cut instead of overflowing.
    EXPECT_EQ(wide::length({top, top, top}), top);
    EXPECT_LE(wide::length({top, 0, 0}), top);
    EXPECT_GE(wide::length({top, 0, 0}), top - (std::int64_t{1} << 32));
    EXPECT_EQ(wide::length({std::numeric_limits<std::int64_t>::min(), 0, 0}), top);
    EXPECT_EQ(wide::length({-top, -top, 0}), top);
    // A big vector that still fits is a part in 2^31 from the truth.
    EXPECT_NEAR(
        static_cast<double>(wide::length({std::int64_t{3} << 60, std::int64_t{4} << 60, 0})),
        static_cast<double>(std::int64_t{5} << 60),
        static_cast<double>(std::int64_t{1} << 31) * 16);
}

TEST(wide_math, products_are_exact_beyond_64_bits_and_cut_when_the_result_does_not_fit) {
    constexpr std::int64_t top = std::numeric_limits<std::int64_t>::max();
    // 2^40 * 2^40 / 2^30 = 2^50 although the product is 2^80.
    EXPECT_EQ(wide::mul30(std::int64_t{1} << 40, std::int64_t{1} << 40), std::int64_t{1} << 50);
    EXPECT_EQ(wide::mul30(-(std::int64_t{1} << 40), std::int64_t{1} << 40),
              -(std::int64_t{1} << 50));
    // Just where the product passes 2^63: (2^32 - 1) * 2^31 / 2^30 = 2^33 - 2, exactly.
    EXPECT_EQ(wide::mul30((std::int64_t{1} << 32) - 1, std::int64_t{1} << 31),
              (std::int64_t{1} << 33) - 2);
    EXPECT_EQ(wide::mul30(std::int64_t{1} << 32, std::int64_t{1} << 31), std::int64_t{1} << 33);
    // 3 * 2^32 * (2^31 + 1) / 2^30 = 3 * 2^33 + 12.
    EXPECT_EQ(wide::mul30(std::int64_t{3} << 32, (std::int64_t{1} << 31) + 1),
              (std::int64_t{3} << 33) + 12);
    // Cut when it does not fit.
    EXPECT_EQ(wide::mul30(top, top), top);
    EXPECT_EQ(wide::mul30(top, -top), -top);
    EXPECT_EQ(wide::mul30(std::numeric_limits<std::int64_t>::min(), 1 << 30), -top);
}

TEST(wide_math, rotating_a_body_far_out_is_exact_up_to_the_stated_range) {
    // The bound of the range: a component of 2^60 - 1 turned by the identity and by a quarter turn.
    const std::int64_t c = (std::int64_t{1} << 60) - 1;
    EXPECT_EQ(wide::rotate(wide::identity(), {c, -c, c}), (wide::vec64{c, -c, c}));
    EXPECT_EQ(wide::unrotate(wide::identity(), {c, -c, c}), (wide::vec64{c, -c, c}));
    const auto quarter = wide::turned(wide::identity(), 1u << 30, 0, 0);
    const auto turned = wide::rotate(quarter, {c, 0, 0});
    EXPECT_EQ(turned.y, -c); // (a quarter turn to the right: the right side now faces astern)
    // A component past 2^32, as the old limit would have had it, is still exact.
    const std::int64_t big = (std::int64_t{1} << 40) + 12345;
    EXPECT_EQ(wide::rotate(wide::identity(), {big, big, big}), (wide::vec64{big, big, big}));
}

TEST(wide_math, the_orthonormal_matrix_of_the_zero_matrix_is_the_zero_matrix) {
    EXPECT_EQ(wide::orthonormal(wide::mat{}), wide::mat{});
    // (A zero ahead column leaves only the right column, made a unit vector.)
    const wide::mat sideways = {wide::one, 0, 0, 0, 0, 0, 0, 0, wide::one};
    EXPECT_EQ(wide::orthonormal(sideways), (wide::mat{wide::one, 0, 0, 0, 0, 0, 0, 0, 0}));
}

TEST(wide_math, a_turn_is_the_flat_worlds_turn_for_combined_and_signed_rates) {
    const auto world = flat_world::make();
    rng gen(0x5EED000F);
    int worst = 0;
    for (int i = 0; i < 20000; ++i) {
        const auto h = static_cast<std::uint16_t>(gen.next());
        // (Within 30 degrees of the level: the flat world's own angles are coarse beyond.)
        const auto p = static_cast<std::uint16_t>(gen.between(-0x1500, 0x1500));
        const auto r = static_cast<std::uint16_t>(gen.next());
        // Rates up to a few degrees either way, any of the three at once, a third of them zero.
        const auto rate = [&]() {
            return gen.next() % 3 == 0 ? std::uint16_t{0}
                                       : static_cast<std::uint16_t>(gen.between(-0x200, 0x200));
        };
        const flight::turn_rates rates{rate(), rate(), rate()};
        flight::attitude ship;
        ship.heading = h, ship.pitch = p, ship.roll = r;
        ship.orientation = flight::matrix_from_angles(world.math, h, p, r);
        flight::turn(ship, world.math, rates);
        // The flat world's pitch angle is the wide world's with the opposite sign (and so is its
        // roll angle: see the camera test); a flat pitch rate raises the nose as a negative wide
        // pitch lowers it, while a flat roll rate turns the angle the way a positive wide roll
        // turns the wide one.
        const auto flat_to_wide = [](std::uint16_t a) {
            return static_cast<std::uint32_t>(a) << 16;
        };
        const auto opposite = [](std::uint16_t a) {
            return static_cast<std::uint32_t>(0 - a) << 16;
        };
        const auto m =
            wide::turned(wide::from_angles(flat_to_wide(h), opposite(p), opposite(r)),
                         flat_to_wide(rates.yaw), opposite(rates.pitch), flat_to_wide(rates.roll));
        wide::angle wh, wp, wr;
        wide::angles_of(m, wh, wp, wr);
        const auto off = [](std::uint32_t wide_angle, std::uint16_t flat) {
            return static_cast<int>(apart(wide_angle, static_cast<std::uint32_t>(flat) << 16) >>
                                    16);
        };
        worst = std::max({worst, off(wh, ship.heading),
                          off(wp, static_cast<std::uint16_t>(0 - ship.pitch)),
                          off(wr, static_cast<std::uint16_t>(0 - ship.roll))});
    }
    RecordProperty("worst_turn_difference_units", worst);
    EXPECT_LE(worst, 40); // (units of 1/65536 of a turn: the flat world's own tables are coarser)
}
