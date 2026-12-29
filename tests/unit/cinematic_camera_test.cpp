// The camera of a cinematic view (games/wide/screens/cinematic_camera.h): where the free eye is
// and which way it looks at each tick, for each motion. The expected numbers are worked out here
// from the formulas of each motion, written out on their own (by hand, or in the test's own
// arithmetic with simple axes), and not taken from what the camera gives.
#include "games/wide/screens/cinematic_camera.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <limits>
#include <random>
#include <vector>

namespace {

using namespace starspeed::games;
using namespace starspeed::games::screens;
namespace wide = starspeed::games::combat::wide;

constexpr std::int64_t fine = 256;
constexpr double q30 = 1073741824.0;
constexpr double pi = 3.14159265358979323846;

/// Where the ship is in most tests, in fine units, and the world's reach.
const wide::vec ship_at{5000 * 256, -3000 * 256, 800 * 256};
constexpr std::int64_t reach = (std::int64_t{1} << 30) + (std::int64_t{1} << 29);

cinematic_view make_view(cinematic_point at, cinematic_point look = {}) {
    cinematic_view v;
    v.id = "t";
    v.at = at;
    v.look_at = look;
    v.avoid_hulls = false;
    return v;
}

cinematic_view with_motion(cinematic_view v, cinematic_motion m) {
    v.motion = m;
    return v;
}

camera_snapshot snap(int tick, wide::vec at = ship_at, wide::mat facing = wide::identity()) {
    camera_snapshot s;
    s.tick = tick;
    s.at = at;
    s.facing = facing;
    return s;
}

/// The ship's attitude after a heading of 90 degrees (its nose to the world's +x, its right to -y).
wide::mat heading_east() {
    return wide::from_angles(std::uint32_t{1} << 30, 0, 0);
}

std::array<double, 3> col(const wide::mat& m, int c) {
    return {m[static_cast<std::size_t>(c)] / q30, m[static_cast<std::size_t>(3 + c)] / q30,
            m[static_cast<std::size_t>(6 + c)] / q30};
}

double dot(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

std::array<double, 3> unit(std::array<double, 3> v) {
    const double n = std::sqrt(dot(v, v));
    return {v[0] / n, v[1] / n, v[2] / n};
}

/// The direction from the eye to the place `to` (fine units).
std::array<double, 3> toward(const wide::free_eye& e, const wide::vec& to) {
    return unit({static_cast<double>(to.x) - e.at.x, static_cast<double>(to.y) - e.at.y,
                 static_cast<double>(to.z) - e.at.z});
}

/// The angle between two directions in degrees (by the arctangent of the cross product and the dot
/// product: the arc cosine loses all but half its figures near 0).
double angle_between(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    const std::array<double, 3> c{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                                  a[0] * b[1] - a[1] * b[0]};
    return std::atan2(std::sqrt(dot(c, c)), dot(a, b)) * 180.0 / pi;
}

wide::vec plus_units(const wide::vec& v, std::int64_t x, std::int64_t y, std::int64_t z) {
    return {static_cast<std::int32_t>(v.x + x * fine), static_cast<std::int32_t>(v.y + y * fine),
            static_cast<std::int32_t>(v.z + z * fine)};
}

} // namespace

// ---- fixed ------------------------------------------------------------------------------------

TEST(CinematicCamera, NoEyeBeforeTheFirstStepAndTheViewIsKept) {
    cinematic_camera camera;
    auto view = make_view({0, -1000, 0});
    view.fov = 45;
    camera.reset(view, 10);
    EXPECT_FALSE(camera.ready());
    EXPECT_EQ(camera.fov(), 45);
    EXPECT_EQ(camera.view().id, "t");
    camera.step(snap(10));
    EXPECT_TRUE(camera.ready());
    camera.reset(view, 10);
    EXPECT_FALSE(camera.ready());
}

TEST(CinematicCamera, FixedStandsWhereTheViewSaysAndLooksAtTheAimPoint) {
    cinematic_camera camera;
    // 1000 units behind the ship's centre, looking at it: the eye looks along +y.
    camera.reset(make_view({0, -1000, 0}), 0);
    camera.step(snap(0));
    EXPECT_EQ(camera.eye().viewer, 0);
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 0, -1000, 0));
    EXPECT_EQ(camera.eye().facing, wide::identity());

    // To the ship's right, looking at its centre: the eye looks along -x. Its ahead column is
    // (-1, 0, 0), its right column (0, 1, 0) (a heading of three quarters of a turn).
    camera.reset(make_view({1000, 0, 0}), 0);
    camera.step(snap(0));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 1000, 0, 0));
    EXPECT_NEAR(col(camera.eye().facing, 1)[0], -1.0, 1e-8);
    EXPECT_NEAR(col(camera.eye().facing, 0)[1], 1.0, 1e-8);
    EXPECT_NEAR(col(camera.eye().facing, 2)[2], 1.0, 1e-8);

    // Above the ship, looking down at it: the eye looks along -z.
    camera.reset(make_view({0, 0, 500}), 0);
    camera.step(snap(0));
    EXPECT_NEAR(col(camera.eye().facing, 1)[2], -1.0, 1e-8);
}

TEST(CinematicCamera, FixedLooksAtAPointOffTheShipsCentre) {
    cinematic_camera camera;
    // At (0, -1000, 0), aiming at (0, 0, 500): the nose is along (0, 1000, 500).
    camera.reset(make_view({0, -1000, 0}, {0, 0, 500}), 0);
    camera.step(snap(0));
    const auto want = unit({0, 1000, 500});
    EXPECT_LT(angle_between(col(camera.eye().facing, 1), want), 1e-5);
}

TEST(CinematicCamera, FixedKeepsRollInTheViewsOwnWay) {
    cinematic_camera camera;
    auto view = make_view({0, -1000, 0});
    view.roll = 90;
    camera.reset(view, 0);
    camera.step(snap(0));
    // A positive roll lowers the right side: the right column points down and the up column right.
    const auto right = col(camera.eye().facing, 0), up = col(camera.eye().facing, 2);
    EXPECT_NEAR(right[2], -1.0, 1e-8);
    EXPECT_NEAR(up[0], 1.0, 1e-8);
}

TEST(CinematicCamera, FixedMovesAndTurnsWithTheShip) {
    // The ship faces east (its nose to +x, its right to -y): the view's place in the ship's axes
    // (100, 200, 50) is (200, -100, 50) in the world, worked out here by hand.
    cinematic_camera camera;
    camera.reset(make_view({100, 200, 50}), 0);
    camera.step(snap(0, ship_at, heading_east()));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 200, -100, 50));

    // What the camera sees of the ship does not change when the ship turns: the camera's attitude
    // in the ship's own axes (the transpose of the ship's attitude times the camera's) is the same
    // for two attitudes of the ship.
    const auto in_ship_axes = [&](const wide::mat& attitude) {
        cinematic_camera c;
        c.reset(make_view({300, -800, 200}, {0, 100, 0}), 0);
        c.step(snap(0, ship_at, attitude));
        std::array<double, 9> out{};
        for (int r = 0; r < 3; ++r)
            for (int k = 0; k < 3; ++k)
                for (int j = 0; j < 3; ++j)
                    out[static_cast<std::size_t>(r * 3 + k)] +=
                        double(attitude[static_cast<std::size_t>(j * 3 + r)]) *
                        double(c.eye().facing[static_cast<std::size_t>(j * 3 + k)]) / q30;
        return out;
    };
    const auto a = in_ship_axes(wide::identity());
    const auto b = in_ship_axes(wide::from_angles(0x30000000u, 0x0c000000u, 0x50000000u));
    for (std::size_t i = 0; i < 9; ++i)
        EXPECT_NEAR(b[i], a[i], 200.0) << i;
}

// ---- orbit ------------------------------------------------------------------------------------

namespace {
cinematic_view orbit_view(cinematic_point at, int degrees, cinematic_orbit_axis axis) {
    cinematic_motion m;
    m.kind = cinematic_motion_kind::orbit;
    m.degrees_per_second = degrees;
    m.axis = axis;
    return with_motion(make_view(at), m);
}
} // namespace

TEST(CinematicCamera, OrbitAboutUpGoesRoundAtTheRateGiven) {
    // 90 degrees a second at 10 ticks a second: a quarter turn in 10 ticks. The camera begins
    // behind the ship and goes round to its left (heading counts to the right, so behind goes
    // left), then ahead, then to its right.
    cinematic_camera camera;
    camera.reset(orbit_view({0, -1000, 0}, 90, cinematic_orbit_axis::up), 0, 10);
    const auto place = [&](int tick) {
        camera.step(snap(tick));
        return camera.eye().at;
    };
    EXPECT_EQ(place(0), plus_units(ship_at, 0, -1000, 0));
    EXPECT_EQ(place(10), plus_units(ship_at, -1000, 0, 0));
    EXPECT_EQ(place(20), plus_units(ship_at, 0, 1000, 0));
    EXPECT_EQ(place(30), plus_units(ship_at, 1000, 0, 0));
    EXPECT_EQ(place(40), plus_units(ship_at, 0, -1000, 0));
    // An eighth of a turn: (-1000 sin 45, -1000 cos 45).
    const auto eighth = place(5);
    EXPECT_NEAR(eighth.x - ship_at.x, -1000 * 256 * std::sqrt(0.5), 3);
    EXPECT_NEAR(eighth.y - ship_at.y, -1000 * 256 * std::sqrt(0.5), 3);
    // Still looking at the ship's centre.
    EXPECT_LT(angle_between(col(camera.eye().facing, 1), toward(camera.eye(), ship_at)), 1e-4);
}

TEST(CinematicCamera, OrbitTheOtherWayAndAboutTheNose) {
    cinematic_camera camera;
    camera.reset(orbit_view({0, -1000, 0}, -90, cinematic_orbit_axis::up), 0, 10);
    camera.step(snap(10));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 1000, 0, 0));

    // About the ship's nose a positive turn lowers the camera's right side: from the right of the
    // ship, a quarter turn puts it below.
    camera.reset(orbit_view({1000, 0, 0}, 90, cinematic_orbit_axis::ahead), 0, 10);
    camera.step(snap(10));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 0, 0, -1000));
    camera.step(snap(20));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, -1000, 0, 0));
}

TEST(CinematicCamera, OrbitReturnsToTheStartAfterAWholeTurnAtAnyRate) {
    // 2 degrees a second at 70 ticks a second: a turn is 180 seconds, 12600 ticks.
    cinematic_camera camera;
    camera.reset(orbit_view({123, -456, 78}, 2, cinematic_orbit_axis::up), 100, 70);
    camera.step(snap(100));
    const auto start = camera.eye();
    camera.step(snap(100 + 12600 / 2));
    EXPECT_NE(camera.eye().at, start.at);
    camera.step(snap(100 + 12600));
    EXPECT_EQ(camera.eye().at, start.at);
    EXPECT_EQ(camera.eye().facing, start.facing);
    // 45 degrees a second at 70 ticks a second is a turn in 8 seconds, 560 ticks.
    camera.reset(orbit_view({123, -456, 78}, 45, cinematic_orbit_axis::up), 0, 70);
    camera.step(snap(0));
    const auto first = camera.eye().at;
    camera.step(snap(560));
    EXPECT_EQ(camera.eye().at, first);
    camera.step(snap(560 * 7));
    EXPECT_EQ(camera.eye().at, first);
}

TEST(CinematicCamera, OrbitIsExactWhereAWholeTurnIsNotAWholeNumberOfTicks) {
    // 11 degrees a second at 70 ticks a second: a turn is 2290.9 ticks, so no tick is exactly a
    // turn on, but 25200 ticks are 11 turns (3960 degrees), and the angle is not added up tick by
    // tick (that would be out by a rounding for each) but worked out whole.
    cinematic_camera camera;
    camera.reset(orbit_view({123, -456, 78}, 11, cinematic_orbit_axis::up), 0, 70);
    camera.step(snap(0));
    const auto first = camera.eye();
    camera.step(snap(2291)); // just past a turn: the camera is close to the start, not on it
    EXPECT_NE(camera.eye().at, first.at);
    EXPECT_LT(std::abs(camera.eye().at.x - first.at.x) + std::abs(camera.eye().at.y - first.at.y),
              2 * 256 * 5);
    camera.step(snap(25200));
    EXPECT_EQ(camera.eye().at, first.at);
    EXPECT_EQ(camera.eye().facing, first.facing);
    camera.step(snap(25200 * 5));
    EXPECT_EQ(camera.eye().at, first.at);
}

TEST(CinematicCamera, OrbitTurnsWithTheShip) {
    // The ship faces east: the camera at (0, -1000, 0) in its axes is at (-1000, 0, 0) in the
    // world; a quarter turn later it is at the ship's left, which is the world's +y.
    cinematic_camera camera;
    camera.reset(orbit_view({0, -1000, 0}, 90, cinematic_orbit_axis::up), 0, 10);
    camera.step(snap(0, ship_at, heading_east()));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, -1000, 0, 0));
    camera.step(snap(10, ship_at, heading_east()));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 0, 1000, 0));
}

// ---- drift ------------------------------------------------------------------------------------

namespace {
cinematic_view drift_view(cinematic_point at, cinematic_point to, int seconds,
                          cinematic_drift_end then) {
    cinematic_motion m;
    m.kind = cinematic_motion_kind::drift;
    m.to = to;
    m.seconds = seconds;
    m.then = then;
    return with_motion(make_view(at), m);
}
} // namespace

TEST(CinematicCamera, DriftGoesInAStraightLineThenHolds) {
    // From (0, -1000, 0) to (1000, -1000, 500) in 2 seconds at 10 ticks a second: 20 ticks.
    cinematic_camera camera;
    camera.reset(drift_view({0, -1000, 0}, {1000, -1000, 500}, 2, cinematic_drift_end::hold), 5,
                 10);
    const auto place = [&](int tick) {
        camera.step(snap(tick));
        return camera.eye().at;
    };
    EXPECT_EQ(place(5), plus_units(ship_at, 0, -1000, 0));
    EXPECT_EQ(place(10), plus_units(ship_at, 250, -1000, 125)); // a quarter of the way
    EXPECT_EQ(place(15), plus_units(ship_at, 500, -1000, 250));
    EXPECT_EQ(place(25), plus_units(ship_at, 1000, -1000, 500));
    EXPECT_EQ(place(26), plus_units(ship_at, 1000, -1000, 500));
    EXPECT_EQ(place(5000), plus_units(ship_at, 1000, -1000, 500));
}

TEST(CinematicCamera, DriftCutsTowardsZeroInFineUnits) {
    // One unit in 14 ticks (seven a second for 2 seconds): 256 fine units over 14 ticks.
    cinematic_camera camera;
    camera.reset(drift_view({0, 0, 0}, {1, -1, 0}, 2, cinematic_drift_end::hold), 0, 7);
    camera.step(snap(1));
    EXPECT_EQ(camera.eye().at.x, ship_at.x + 18); // 256 / 14 = 18.28
    EXPECT_EQ(camera.eye().at.y, ship_at.y - 18);
    camera.step(snap(13));
    EXPECT_EQ(camera.eye().at.x, ship_at.x + 237); // 256 * 13 / 14 = 237.7
    EXPECT_EQ(camera.eye().at.y, ship_at.y - 237);
}

TEST(CinematicCamera, DriftBackGoesToAndFroOnceAndStays) {
    cinematic_camera camera;
    camera.reset(drift_view({0, -1000, 0}, {1000, -1000, 0}, 2, cinematic_drift_end::back), 0, 10);
    const auto x = [&](int tick) {
        camera.step(snap(tick));
        return (camera.eye().at.x - ship_at.x) / 256;
    };
    EXPECT_EQ(x(10), 500);
    EXPECT_EQ(x(20), 1000);
    EXPECT_EQ(x(30), 500);
    EXPECT_EQ(x(40), 0);
    EXPECT_EQ(x(50), 0);
    EXPECT_EQ(x(4000), 0);
}

TEST(CinematicCamera, DriftLoopGoesToAndFroForEver) {
    cinematic_camera camera;
    camera.reset(drift_view({0, -1000, 0}, {1000, -1000, 0}, 2, cinematic_drift_end::loop), 0, 10);
    const auto x = [&](int tick) {
        camera.step(snap(tick));
        return (camera.eye().at.x - ship_at.x) / 256;
    };
    EXPECT_EQ(x(20), 1000);
    EXPECT_EQ(x(30), 500);
    EXPECT_EQ(x(40), 0);
    EXPECT_EQ(x(50), 500);
    EXPECT_EQ(x(60), 1000);
    EXPECT_EQ(x(40 * 1000 + 10), 250 * 2);
    EXPECT_EQ(x(40 * 1000 + 20), 1000);
}

TEST(CinematicCamera, DriftFollowsTheShipsAxes) {
    cinematic_camera camera;
    camera.reset(drift_view({0, -1000, 0}, {0, -2000, 0}, 2, cinematic_drift_end::hold), 0, 10);
    camera.step(snap(20, ship_at, heading_east()));
    // 2000 units behind a ship facing east is 2000 units west.
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, -2000, 0, 0));
}

// ---- chase ------------------------------------------------------------------------------------

namespace {
cinematic_view chase_view(int place_lag, int turn_lag) {
    cinematic_motion m;
    m.kind = cinematic_motion_kind::chase;
    m.place_lag = place_lag;
    m.turn_lag = turn_lag;
    return with_motion(make_view({0, -1000, 300}, {0, 500, 0}), m);
}
} // namespace

TEST(CinematicCamera, ChaseStartsAtRestAndFollowsAShipThatHoldsStill) {
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    for (int tick = 0; tick < 300; ++tick) {
        camera.step(snap(tick));
        EXPECT_EQ(camera.eye().at, plus_units(ship_at, 0, -1000, 300)) << tick;
    }
}

TEST(CinematicCamera, ChaseWithNoLagIsTheShipItself) {
    cinematic_camera lag, fixed;
    lag.reset(chase_view(0, 0), 0, 70);
    fixed.reset(make_view({0, -1000, 300}, {0, 500, 0}), 0, 70);
    wide::vec at = ship_at;
    wide::mat facing = wide::identity();
    for (int tick = 0; tick < 50; ++tick) {
        at.x += 3000;
        facing = wide::from_angles(static_cast<std::uint32_t>(tick) * 0x01000000u, 0, 0);
        lag.step(snap(tick, at, facing));
        fixed.step(snap(tick, at, facing));
        EXPECT_EQ(lag.eye().at, fixed.eye().at) << tick;
        EXPECT_EQ(lag.eye().facing, fixed.eye().facing) << tick;
    }
}

TEST(CinematicCamera, ChasePlaceSettlesWithinTheLagAndNeverOvershoots) {
    // The ship jumps 2000 units east and 600 units up at tick 100 and stays; 50 hundredths of a
    // second at 70 ticks a second is 35 ticks. The camera is 1000 units behind it (-y), so its x
    // and z are the ship's, shifted by the view's place.
    cinematic_camera camera;
    camera.reset(chase_view(50, 50), 0, 70);
    const wide::vec after = plus_units(ship_at, 2000, 0, 600);
    std::int64_t last_x = 0, last_z = 0;
    bool first = true;
    for (int tick = 0; tick < 600; ++tick) {
        camera.step(snap(tick, tick < 100 ? ship_at : after));
        const std::int64_t x = camera.eye().at.x, z = camera.eye().at.z;
        const std::int64_t goal_x = after.x, goal_z = after.z + 300 * 256;
        // Never past where it is going.
        EXPECT_LE(x, goal_x) << tick;
        EXPECT_LE(z, goal_z) << tick;
        if (!first) { // never goes back
            EXPECT_GE(x, last_x) << tick;
            EXPECT_GE(z, last_z) << tick;
        }
        first = false;
        last_x = x;
        last_z = z;
        if (tick == 100 + 35) {
            // Within the lag all but a sixty-fourth of the gap is closed.
            EXPECT_GE(x, goal_x - (2000 * 256) / 64) << x;
            EXPECT_GE(z, goal_z - (600 * 256) / 64) << z;
        }
    }
    // And in the end it is exactly there.
    EXPECT_EQ(camera.eye().at, plus_units(after, 0, -1000, 300));
}

TEST(CinematicCamera, ChaseSettlesToTheSameSpotWhateverTheLag) {
    for (const int lag : {1, 10, 50, 100, 400, 1000}) {
        cinematic_camera camera;
        camera.reset(chase_view(lag, lag), 0, 70);
        const wide::vec after = plus_units(ship_at, -900, 700, -200);
        const int lag_ticks = (lag * 70 + 99) / 100;
        double first_gap = 0;
        for (int tick = 0; tick < 3000; ++tick) {
            camera.step(snap(tick, tick < 10 ? ship_at : after));
            const auto want = plus_units(after, 0, -1000, 300);
            const double gap = std::sqrt(std::pow(double(camera.eye().at.x) - want.x, 2) +
                                         std::pow(double(camera.eye().at.y) - want.y, 2) +
                                         std::pow(double(camera.eye().at.z) - want.z, 2));
            if (tick == 10)
                first_gap = std::sqrt(std::pow(900.0 * 256, 2) + std::pow(700.0 * 256, 2) +
                                      std::pow(200.0 * 256, 2));
            if (tick == 10 + lag_ticks - 1) { // the filter has stepped lag_ticks times
                EXPECT_LE(gap, first_gap / 64 * 1.01) << "lag " << lag;
            }
        }
        EXPECT_EQ(camera.eye().at, plus_units(after, 0, -1000, 300)) << "lag " << lag;
    }
}

TEST(CinematicCamera, ChaseAttitudeSwingsLateAndSettlesWithoutOvershoot) {
    // The ship changes its attitude at tick 20 and keeps it. The camera's attitude is the lagged
    // ship's times the view's constant aim, so the gap to where it is going is the lagged ship's
    // (the nose never turns back; the up may go a little way off while the nose swings).
    const std::array<wide::mat, 5> goals{
        heading_east(),                                            // 90 degrees to the right
        wide::from_angles(std::uint32_t{1} << 31, 0, 0),           // right about
        wide::from_angles(0, 0x20000000u, 0),                      // up by 45 degrees
        wide::from_angles(0, 0, std::uint32_t{1} << 30),           // a roll of 90 degrees
        wide::from_angles(0x30000000u, 0x15000000u, 0x50000000u)}; // all three
    for (const auto& goal_attitude : goals) {
        cinematic_camera camera, goal;
        camera.reset(chase_view(50, 30), 0, 70);
        goal.reset(make_view({0, -1000, 300}, {0, 500, 0}), 0, 70);
        goal.step(snap(0, ship_at, goal_attitude));
        // A camera that looks straight along the lagged ship's nose, with its up the ship's, so
        // that its attitude is the lagged ship's own.
        cinematic_camera plain;
        {
            cinematic_motion m;
            m.kind = cinematic_motion_kind::chase;
            m.place_lag = 50;
            m.turn_lag = 30;
            plain.reset(with_motion(make_view({0, -1000, 0}), m), 0, 70);
        }
        // What the nose and the up have to turn: the nose's swing S, then the twist T of the up
        // about the nose that is left once the swing is done (the turn about the axis that carries
        // the nose, or about the up for a nose turned right about).
        const auto start_nose = col(wide::identity(), 1), goal_nose = col(goal_attitude, 1);
        const double swing = angle_between(start_nose, goal_nose);
        std::array<double, 3> axis{start_nose[1] * goal_nose[2] - start_nose[2] * goal_nose[1],
                                   start_nose[2] * goal_nose[0] - start_nose[0] * goal_nose[2],
                                   start_nose[0] * goal_nose[1] - start_nose[1] * goal_nose[0]};
        axis = dot(axis, axis) < 1e-12 ? col(wide::identity(), 2) : unit(axis);
        const double rad = swing * pi / 180.0;
        const auto up0 = col(wide::identity(), 2);
        const std::array<double, 3> across{axis[1] * up0[2] - axis[2] * up0[1],
                                           axis[2] * up0[0] - axis[0] * up0[2],
                                           axis[0] * up0[1] - axis[1] * up0[0]};
        std::array<double, 3> up_after;
        for (std::size_t i = 0; i < 3; ++i)
            up_after[i] = up0[i] * std::cos(rad) + across[i] * std::sin(rad) +
                          axis[i] * dot(axis, up0) * (1 - std::cos(rad));
        const double twist = angle_between(up_after, col(goal_attitude, 2));
        double nose_before = 1e9, up_before = 1e9;
        for (int tick = 0; tick < 1200; ++tick) {
            camera.step(snap(tick, ship_at, tick < 20 ? wide::identity() : goal_attitude));
            plain.step(snap(tick, ship_at, tick < 20 ? wide::identity() : goal_attitude));
            if (tick < 20)
                continue;
            const double nose =
                angle_between(col(camera.eye().facing, 1), col(goal.eye().facing, 1));
            const double up = angle_between(col(camera.eye().facing, 2), col(goal.eye().facing, 2));
            EXPECT_LE(nose, nose_before + 1e-6) << tick;
            EXPECT_LE(up, up_before + 0.05) << tick;
            nose_before = nose;
            up_before = up;
            // 30 hundredths of a second at 70 ticks a second is 21 ticks: the filter has been
            // stepped 21 times at tick 40.
            if (tick == 40) { // stepped from tick 20 to 40: 21 times
                // All but a sixty-fourth of the swing, and of the twist, is done: what is left of
                // the nose's gap is a sixty-fourth of the swing, and of the up's gap the two
                // sixty-fourths together (a hundredth of a degree is for the rounding).
                const double nose_left =
                    angle_between(col(plain.eye().facing, 1), col(goal_attitude, 1));
                const double up_left =
                    angle_between(col(plain.eye().facing, 2), col(goal_attitude, 2));
                EXPECT_LE(nose_left, swing / 64 + 0.01);
                EXPECT_LE(up_left, (swing + twist) / 64 + 0.01);
            }
        }
        EXPECT_EQ(camera.eye().facing, goal.eye().facing);
    }
}

namespace {
/// How far (fine units, each axis) the chase's camera may be from the place it is to keep once it
/// has settled: the filter closes at least a unit a tick and gets within 1 / share (about 35) of
/// a speed it is led by.
constexpr std::int64_t settled_within = 64;

/// A ship that flies at `per_tick` fine units a tick on each axis from `ship_at`, at tick `tick`.
wide::vec flown(const wide::vec& per_tick, int tick) {
    return {static_cast<std::int32_t>(ship_at.x + per_tick.x * tick),
            static_cast<std::int32_t>(ship_at.y + per_tick.y * tick),
            static_cast<std::int32_t>(ship_at.z + per_tick.z * tick)};
}

/// The most any one axis of `a` is from `b`.
std::int64_t apart(const wide::vec& a, const wide::vec& b) {
    return std::max({std::abs(std::int64_t{a.x} - b.x), std::abs(std::int64_t{a.y} - b.y),
                     std::abs(std::int64_t{a.z} - b.z)});
}

/// A ship at (x, ship's y and z) as a place.
wide::vec along_x(std::int64_t x) {
    return {static_cast<std::int32_t>(x), ship_at.y, ship_at.z};
}
} // namespace

TEST(CinematicCamera, ChaseKeepsTheViewsOffsetFromAShipThatFliesAtAnySteadySpeed) {
    // The camera is 1000 units behind the ship and 300 above, whatever the ship's speed: a filter
    // that lagged the ship's place alone would trail it by the speed times its time constant (a
    // quarter of the lag: 8.4 ticks at 50 hundredths of a second), from 7 units at 1 a tick to
    // 1850 at 250.
    for (const int units : {1, 10, 60, 250}) {
        for (const bool east : {true, false}) {
            cinematic_camera camera;
            camera.reset(chase_view(50, 30), 0, 70);
            // East: the ship's nose along its way, to the world's +x. Else the ship holds its
            // attitude and goes sideways and up, as the thrusters may take it.
            const wide::vec per_tick = east ? wide::vec{units * 256, 0, 0}
                                            : wide::vec{-units * 256, units * 128, units * 64};
            for (int tick = 0; tick < 400; ++tick) {
                const auto at = flown(per_tick, tick);
                camera.step(snap(tick, at, east ? heading_east() : wide::identity()));
                const wide::vec want =
                    east ? plus_units(at, -1000, 0, 300) : plus_units(at, 0, -1000, 300);
                EXPECT_LE(apart(camera.eye().at, want), settled_within)
                    << units << (east ? " east " : " sideways ") << tick;
            }
        }
    }
}

TEST(CinematicCamera,
     ChaseSpeedingUpFallsBehindByLessThanAThirdOfTheChangeTimesTheLagAndCatchesUp) {
    // At rest, then 50 ticks of 2 units a tick more each tick (to 100 units a tick), then steady,
    // flying east: the camera falls behind along the way, by less than the step response of a
    // filter led by a speed that follows late (0.37 of the change in speed times the filter's time
    // constant, a quarter of the lag, 8.4 ticks here: the change is made over 50 ticks, so less),
    // and comes back to its place.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t x = ship_at.x, speed = 0, deepest = 0;
    for (int tick = 0; tick < 900; ++tick) {
        if (tick >= 100 && tick < 150)
            speed += 2 * 256;
        x += speed;
        const auto at = along_x(x);
        camera.step(snap(tick, at, heading_east()));
        const std::int64_t behind = (at.x - 1000 * 256) - camera.eye().at.x;
        deepest = std::max(deepest, behind);
        EXPECT_GE(behind, -settled_within) << tick; // never ahead of its place
        if (tick < 100) {
            EXPECT_LE(apart(camera.eye().at, plus_units(at, -1000, 0, 300)), settled_within);
        }
    }
    EXPECT_GT(deepest, 100 * 256); // it did fall behind
    EXPECT_LT(deepest, 100 * 256 * 9 * 37 / 100);
    // (After 750 ticks it is back.)
    EXPECT_LE(apart(camera.eye().at, plus_units(along_x(x), -1000, 0, 300)), settled_within);
}

TEST(CinematicCamera, ChaseSlowingOrStoppingKeepsWithTheShipAndNeverRunsOnPastIt) {
    // Flying east at 100 units a tick, the ship stops dead (and, in the second run, slows to a
    // third of its speed): the camera is where it would be for the ship at once, not carried on
    // ahead of it by the speed it had.
    for (const int slowed_to : {0, 33}) {
        cinematic_camera camera;
        camera.reset(chase_view(50, 30), 0, 70);
        std::int64_t x = ship_at.x;
        for (int tick = 0; tick < 700; ++tick) {
            x += (tick < 300 ? 100 : slowed_to) * 256;
            const auto at = along_x(x);
            camera.step(snap(tick, at, heading_east()));
            const std::int64_t ahead = camera.eye().at.x - (at.x - 1000 * 256);
            EXPECT_LE(ahead, settled_within) << slowed_to << " " << tick;
            if (tick < 300 || tick >= 300 + 8 * 35) {
                EXPECT_LE(std::abs(ahead), settled_within) << slowed_to << " " << tick;
            }
        }
    }
}

TEST(CinematicCamera, ChaseTurningSwingsLateAndSettlesOnTheOffsetWhileTheShipFliesOn) {
    // Flying east at 50 units a tick with its nose east (the camera behind it, to the west), the
    // ship turns its nose to the north at tick 300 and flies on east: the camera swings after the
    // nose, 30 hundredths of a second late, and settles 1000 units south of the ship.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t previous_off = -1;
    for (int tick = 0; tick < 700; ++tick) {
        const wide::vec at = flown({50 * 256, 0, 0}, tick);
        const bool turned = tick >= 300;
        camera.step(snap(tick, at, turned ? wide::identity() : heading_east()));
        const wide::vec want =
            turned ? plus_units(at, 0, -1000, 300) : plus_units(at, -1000, 0, 300);
        const std::int64_t off = apart(camera.eye().at, want);
        if (tick < 300) {
            EXPECT_LE(off, settled_within) << tick;
        }
        if (tick == 302) { // late: still near where it was
            EXPECT_GT(off, 50 * 256);
        }
        if (tick > 302) { // and it comes in without going back out
            EXPECT_LE(off, previous_off + 1) << tick;
        }
        if (tick >= 300 + 8 * 21 + 20) {
            EXPECT_LE(off, settled_within) << tick;
        }
        previous_off = off;
    }
}

TEST(CinematicCamera, ChaseBendingTheCourseIsBoundedAndSettles) {
    // The ship's way turns from east to north at 100 units a tick in one tick (a change of 141
    // units a tick, a jump, and a bend of more than 60 degrees: the lead is cut at once): the
    // camera is off its place by at most 0.37 of that times the filter's time constant (a quarter
    // of the lag), and then is back on it.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t x = ship_at.x, y = ship_at.y, worst = 0;
    for (int tick = 0; tick < 900; ++tick) {
        (tick < 200 ? x : y) += 100 * 256;
        const wide::vec at{static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), ship_at.z};
        camera.step(snap(tick, at));
        const std::int64_t off = apart(camera.eye().at, plus_units(at, 0, -1000, 300));
        worst = std::max(worst, off);
        if (tick < 200 || tick >= 200 + 8 * 35) {
            EXPECT_LE(off, settled_within) << tick;
        }
    }
    EXPECT_LT(worst, 141 * 256 * 9 * 37 / 100);
}

TEST(CinematicCamera, ChaseNeverComesNearerTheShipThanTheViewsOffsetWhileItSpeedsUpAndStops) {
    // With the ship's own hull (a sphere of 600 units) in the list of hulls to keep out of, the
    // camera stays the offset's distance (1044 units) from the ship or more at every tick of a run
    // up to speed, a cruise and a stop: it is never in the hull and never has to be moved out.
    auto view = chase_view(50, 30);
    view.avoid_hulls = true;
    cinematic_camera camera;
    camera.reset(view, 0, 70);
    std::int64_t x = ship_at.x, speed = 0;
    for (int tick = 0; tick < 900; ++tick) {
        if (tick >= 50 && tick < 100)
            speed += 4 * 256;
        if (tick == 500)
            speed = 0;
        x += speed;
        const auto at = along_x(x);
        const std::array<camera_hull, 1> hulls{camera_hull{at, heading_east(), nullptr, 600, true}};
        auto s = snap(tick, at, heading_east());
        s.hulls = hulls;
        camera.step(s);
        const auto d = std::sqrt(std::pow(double(camera.eye().at.x) - at.x, 2) +
                                 std::pow(double(camera.eye().at.y) - at.y, 2) +
                                 std::pow(double(camera.eye().at.z) - at.z, 2));
        EXPECT_GE(d, std::sqrt(1000.0 * 1000 + 300.0 * 300) * 256 - 64) << tick;
    }
}

TEST(CinematicCamera, ChaseTakesTheMoveOfAShipSetDownAsAGapAndNotASpeed) {
    // A ship set down 300 units off (more than a ship flies in a tick) while it holds still: the
    // camera closes the gap as the filter always did, with no run on past the place.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    const auto after = plus_units(ship_at, 300, 0, 0);
    for (int tick = 0; tick < 300; ++tick) {
        camera.step(snap(tick, tick < 50 ? ship_at : after));
        EXPECT_LE(camera.eye().at.x, plus_units(after, 0, -1000, 300).x) << tick;
    }
    EXPECT_EQ(camera.eye().at, plus_units(after, 0, -1000, 300));
}

namespace {
/// The ship's attitude after a heading of `turns` of a whole turn (to the right), as 2^32 to the
/// turn; `heading` is how many such units it has turned.
wide::mat heading_of(std::int64_t units) {
    return wide::from_angles(static_cast<std::uint32_t>(units), 0, 0);
}

/// How far (degrees, signed: positive is ahead in the turn to the right) the chase's camera is
/// round the ship from where it keeps `at` in the ship's axes (1000 units behind, 300 up), for a
/// ship that has turned `units` of 2^32 to the turn. The camera's horizontal bearing from the
/// ship is counted from +y toward +x, like a heading.
double swing_degrees(const wide::free_eye& eye, const wide::vec& ship, std::int64_t units) {
    const double bearing = std::atan2(double(eye.at.x) - ship.x, double(eye.at.y) - ship.y);
    const double kept = 2.0 * pi * double(units) / 4294967296.0 + pi;
    double gap = (bearing - kept) * 180.0 / pi;
    while (gap > 180)
        gap -= 360;
    while (gap < -180)
        gap += 360;
    return gap;
}

/// `degrees` a tick, in units of 2^32 to the turn.
std::int64_t units_of(double degrees) {
    return std::llround(degrees / 360.0 * 4294967296.0);
}
} // namespace

TEST(CinematicCamera, ChaseKeepsTheViewsAngleToAShipThatTurnsAtAnySteadyRate) {
    // The camera is round the ship at the angle the view says (behind it) however fast it turns
    // (here at the rate of a mouse swept steadily): a filter that lagged the attitude alone would
    // hold the camera back by the rate times its time constant (a quarter of the lag: 5 ticks at
    // 30 hundredths of a second): 0.2 degrees at 0.05 degrees a tick, 12 degrees at 3.
    for (const double rate : {0.05, 0.3, 1.0, 3.0}) {
        cinematic_camera camera;
        camera.reset(chase_view(50, 30), 0, 70);
        double worst = 0;
        for (int tick = 0; tick < 400; ++tick) {
            const auto units = units_of(rate) * tick;
            camera.step(snap(tick, ship_at, heading_of(units)));
            const double gap = swing_degrees(camera.eye(), ship_at, units);
            worst = std::max(worst, std::abs(gap));
            EXPECT_NEAR(gap, 0.0, 0.05) << rate << " degrees a tick, tick " << tick;
        }
        EXPECT_LT(worst, 0.05) << rate;
    }
}

TEST(CinematicCamera, ChaseTurnStartingAndStoppingKeepsWithinATicksTurnOfTheShip) {
    // A steady turn of a degree a tick from tick 100 to 250, then none: the camera falls behind
    // when the turn starts by less than a tick's turn and catches up; when the turn stops the lead
    // is cut at once, so it does not go past the ship's heading by more than a tick's turn either,
    // and it settles on the heading.
    constexpr double rate = 1.0;
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t units = 0;
    double behind = 0, ahead = 0;
    for (int tick = 0; tick < 700; ++tick) {
        if (tick >= 100 && tick < 250)
            units += units_of(rate);
        camera.step(snap(tick, ship_at, heading_of(units)));
        const double gap = swing_degrees(camera.eye(), ship_at, units);
        behind = std::min(behind, gap);
        ahead = std::max(ahead, gap);
        if (tick < 100 || tick >= 250 + 8 * 21) {
            EXPECT_NEAR(gap, 0.0, 0.05) << tick;
        }
    }
    EXPECT_LT(behind, -0.05) << "it fell behind a little";
    EXPECT_GT(behind, -rate);
    EXPECT_LT(ahead, rate);
}

TEST(CinematicCamera, ChaseTurnDrawnBetweenTheFramesIsAnUnevenSteadyTurnToTheCamera) {
    // The screen draws a turn the fight made at its frames, 4 or 5 ticks apart (5, 5, 4, ...),
    // spread over the ticks between them: the ship turns a little each tick, a fifth of a frame's
    // turn in two frames and a quarter in the third. At 1.4 degrees a frame the camera's angle
    // changes at every tick, never goes back, and is never more than a fifth of a degree from where
    // the ship is (the plain filter: more than a degree and a half).
    constexpr double per_frame = 1.4;
    constexpr std::array<int, 3> spacing{5, 5, 4};
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t frame_start = 0;
    int in_frame = 0, which = 0;
    int span = spacing[0];
    double last = 0, worst = 0;
    for (int tick = 0; tick < 600; ++tick) {
        if (in_frame == span) {
            frame_start += units_of(per_frame);
            in_frame = 0;
            span = spacing[static_cast<std::size_t>(++which % 3)];
        }
        ++in_frame;
        const auto units = frame_start + units_of(per_frame) * in_frame / span;
        camera.step(snap(tick, ship_at, heading_of(units)));
        const double gap = swing_degrees(camera.eye(), ship_at, units);
        const double bearing = std::atan2(double(camera.eye().at.x) - ship_at.x,
                                          double(camera.eye().at.y) - ship_at.y);
        double moved = bearing - last;
        if (moved < -pi)
            moved += 2 * pi;
        if (tick >= 100) {
            EXPECT_GT(moved, 0.0) << "turns every tick, tick " << tick;
            worst = std::max(worst, std::abs(gap));
        }
        last = bearing;
    }
    EXPECT_LT(worst, 0.2);
}

TEST(CinematicCamera, ChaseTurnThatIsSetDownLeavesNoLeadToSwingTheWrongWay) {
    // A ship that turns 1 degree a tick is put in an attitude a quarter of a turn on (more than a
    // sixteenth of a turn in a tick): the turn it was making is no longer a rate to lead on, and
    // the camera comes in from where it was to the ship's heading without going past it.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t units = 0;
    double most_past = 0;
    for (int tick = 0; tick < 500; ++tick) {
        units += tick < 200 ? units_of(1.0) : 0;
        if (tick == 200)
            units += std::int64_t{1} << 30;
        camera.step(snap(tick, ship_at, heading_of(units)));
        if (tick > 200) {
            const double gap = swing_degrees(camera.eye(), ship_at, units);
            // (The camera is behind the new heading: its gap is negative, and it only comes in.)
            most_past = std::max(most_past, gap);
        }
    }
    EXPECT_LT(most_past, 0.05);
}

TEST(CinematicCamera, ChaseSlowingSmoothlyRunsAheadByAboutTheBrakingTimesTheLagSquaredAtMost) {
    // A ship that flies east at 8 units a tick and brakes evenly to a stop in 140 ticks (a tenth
    // of a unit a tick each tick): the speed the camera is led by follows late, so the camera runs
    // ahead of its place by about the braking times the square of the filter's time constant (a
    // quarter of the lag, 8.4 ticks: 0.057 * 8.4^2 = 4 units, not more than a third more), and is
    // on its place a lag after the stop.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    constexpr std::int64_t top = 8 * 256;
    std::int64_t x = ship_at.x, most_ahead = 0;
    for (int tick = 0; tick < 700; ++tick) {
        const std::int64_t speed =
            tick < 200 ? top : std::max<std::int64_t>(0, top - (tick - 200) * top / 140);
        x += speed;
        const auto at = along_x(x);
        camera.step(snap(tick, at, heading_east()));
        const std::int64_t ahead = camera.eye().at.x - (at.x - 1000 * 256);
        most_ahead = std::max(most_ahead, ahead);
        if (tick >= 200 + 140 + 8 * 35) {
            EXPECT_LE(std::abs(ahead), settled_within) << tick;
        }
    }
    EXPECT_GT(most_ahead, 256) << "it ran ahead a little";
    EXPECT_LT(most_ahead, 5 * 256);
}

TEST(CinematicCamera, ChaseBeginsALeadAtOnceAtTheFirstMovingTickAfterTimeCoveredByAPage) {
    // A ship flying east at 8 units a tick has a page over it for a while: when the cockpit is
    // shown again the ship is drawn where it is, stands for the ticks to the next frame and then
    // moves on. The camera is moved on by the jump (it keeps its place from the ship) and takes the
    // first move as the speed at once: the old band does not come back (the lead rebuilt from
    // nothing over a lag leaves the camera 25 units behind).
    for (const bool told : {true, false}) {
        cinematic_camera camera;
        camera.reset(chase_view(50, 30), 0, 70);
        std::int64_t x = ship_at.x, worst = 0;
        for (int tick = 0; tick < 500; ++tick) {
            // (A jump of 4 ticks' flight at tick 300, and then the ship stands for 4 ticks.)
            if (tick == 300)
                x += 4 * 8 * 256;
            else if (tick < 300 || tick >= 305)
                x += 8 * 256;
            const auto at = along_x(x);
            auto s = snap(tick, at, heading_east());
            s.resumed = told && tick == 300;
            camera.step(s);
            if (tick >= 305 && tick < 400)
                worst = std::max(worst, std::abs(std::int64_t{camera.eye().at.x} -
                                                 (std::int64_t{at.x} - 1000 * 256)));
        }
        if (told)
            EXPECT_LE(worst, 256) << "the camera kept its place from the ship";
        else
            EXPECT_GT(worst, 10 * 256) << "the lead rebuilt from nothing leaves the camera behind";
    }
}

TEST(CinematicCamera, ChaseCutsTheLeadWhereTheCourseTurnsBack) {
    // A ship flying east at 8 units a tick turns back and flies west at 8: the speed the camera is
    // led by is the new one at once (the course bends by more than 60 degrees), so the camera keeps
    // its place from the ship and does not go on east with the speed it had.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t x = ship_at.x, worst = 0;
    for (int tick = 0; tick < 500; ++tick) {
        x += (tick < 250 ? 8 : -8) * 256;
        const auto at = along_x(x);
        camera.step(snap(tick, at, heading_east()));
        if (tick >= 250 && tick < 300)
            worst = std::max(worst, std::abs(std::int64_t{camera.eye().at.x} -
                                             (std::int64_t{at.x} - 1000 * 256)));
    }
    EXPECT_LE(worst, settled_within);
}

TEST(CinematicCamera, ChaseBegunInTheTicksAfterAPageTakesItsLeadsFromTheFirstMovingTick) {
    // A view that comes up as a page closes, while the ship is drawn standing for some ticks and
    // then flies on east at 8 units a tick: the standing ticks are no speed, so the camera is
    // rigid with the ship from the first tick it moves (the lead built from nothing over a lag
    // leaves it 25 units behind).
    for (const bool told : {true, false}) {
        cinematic_camera camera;
        camera.reset(chase_view(50, 30), 0, 70);
        std::int64_t x = ship_at.x;
        std::int64_t worst = 0;
        for (int tick = 0; tick < 300; ++tick) {
            if (tick > 3)
                x += 8 * 256;
            const auto at = along_x(x);
            auto s = snap(tick, at, heading_east());
            s.resumed = told && tick == 0;
            camera.step(s);
            if (tick >= 6 && tick < 100)
                worst = std::max(worst, std::abs(std::int64_t{camera.eye().at.x} -
                                                 (std::int64_t{at.x} - 1000 * 256)));
        }
        if (told)
            EXPECT_LE(worst, 256);
        else
            EXPECT_GT(worst, 10 * 256);
    }
}

TEST(CinematicCamera, ChaseCarriesTheCameraWithAnyMoveMadeInTimeThatWasNotSeen) {
    // The ship is drawn 400 units further on (more than a ship flies in a tick) when a page closes:
    // that is time that went by, not a ship set down in sight, and the camera keeps its place from
    // the ship at once instead of closing a gap of 400 units over the lag.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t x = ship_at.x;
    for (int tick = 0; tick < 200; ++tick) {
        if (tick == 100)
            x += 400 * 256;
        else if (tick < 100 || tick >= 104)
            x += 8 * 256;
        const auto at = along_x(x);
        auto s = snap(tick, at, heading_east());
        s.resumed = tick == 100;
        camera.step(s);
        if (tick >= 100 && tick < 104) {
            EXPECT_LE(std::abs(std::int64_t{camera.eye().at.x} - (std::int64_t{at.x} - 1000 * 256)),
                      settled_within)
                << tick;
        }
    }
}

TEST(CinematicCamera, ChaseCutsTheLeadAtOnceWhereAJumpOfSpeedBouncesTheShipBack) {
    // A ship flying east at 8 units a tick is turned back and flies west at 9: a change of 17
    // units a tick is a jump, but the lead is cut where the course bends back all the same, so
    // the camera does not go on east for the tick.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t x = ship_at.x, worst = 0;
    for (int tick = 0; tick < 400; ++tick) {
        x += (tick < 250 ? 8 : -9) * 256;
        const auto at = along_x(x);
        camera.step(snap(tick, at, heading_east()));
        if (tick >= 250 && tick < 300)
            worst = std::max(worst, std::abs(std::int64_t{camera.eye().at.x} -
                                             (std::int64_t{at.x} - 1000 * 256)));
    }
    EXPECT_LE(worst, settled_within);
}

TEST(CinematicCamera, ChaseDoesNotTakeAJumpOfOneTickForASpeed) {
    // A ship flying east at 8 units a tick is drawn 40 units ahead of its way for one tick (a
    // place the screen could not blend, a push) and back on it the tick after: the camera takes
    // the place's jump as the filter always did, but the speeds of those two ticks (+40 and -32
    // units a tick, changes of more than 16) are no speeds: the lead is not raised by the one
    // and not cut by the other, and the camera is where it should be as soon as the filter has
    // closed the jump.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    std::int64_t x = ship_at.x, worst = 0;
    for (int tick = 0; tick < 500; ++tick) {
        x += 8 * 256;
        const auto at = along_x(tick == 300 ? x + 40 * 256 : x);
        camera.step(snap(tick, at, heading_east()));
        if (tick >= 340)
            worst = std::max(worst, std::abs(std::int64_t{camera.eye().at.x} -
                                             (std::int64_t{at.x} - 1000 * 256)));
    }
    EXPECT_LE(worst, settled_within);
}

TEST(CinematicCamera, ChaseKeepsNearTheViewsOffsetWhileTheCourseCurvesAtASteadyRate) {
    // The ship flies at 8 units a tick and its way (and its nose with it) turns 1 degree a tick
    // for 180 ticks: the speed the place is led by follows the way late, so the camera is off its
    // place by about the speed times the turn (in radians a tick) times the square of the filter's
    // time constant, twice, 5 units here, while it turns, and is back on it a lag after.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    double x = ship_at.x, y = ship_at.y, worst = 0;
    std::int64_t units = 0;
    for (int tick = 0; tick < 700; ++tick) {
        if (tick > 100 && tick <= 280)
            units += units_of(1.0);
        const double way = 2.0 * pi * double(units) / 4294967296.0;
        x += 8 * 256 * std::sin(way);
        y += 8 * 256 * std::cos(way);
        const wide::vec at{static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), ship_at.z};
        camera.step(snap(tick, at, heading_of(units)));
        const double kept_x = at.x - 1000 * 256 * std::sin(way);
        const double kept_y = at.y - 1000 * 256 * std::cos(way);
        const double off = std::hypot(camera.eye().at.x - kept_x, camera.eye().at.y - kept_y);
        if (tick >= 100)
            worst = std::max(worst, off);
        if (tick >= 280 + 8 * 35) {
            EXPECT_LT(off, 64.0) << tick;
        }
    }
    EXPECT_GT(worst, 2 * 256.0) << "the lead follows the way late";
    EXPECT_LT(worst, 10 * 256.0);
}

TEST(CinematicCamera, ChaseDoesNotDependOnTheFrameRate) {
    // The ship holds still after a jump: the same ticks stepped one by one or five at a time.
    cinematic_camera every, fifth;
    every.reset(chase_view(80, 60), 0, 70);
    fifth.reset(chase_view(80, 60), 0, 70);
    const auto goal = wide::from_angles(0x30000000u, 0x0c000000u, 0);
    for (int tick = 0; tick <= 200; ++tick) {
        const auto at = tick < 10 ? ship_at : plus_units(ship_at, 800, -300, 40);
        const auto facing = tick < 10 ? wide::identity() : goal;
        every.step(snap(tick, at, facing));
        if (tick <= 10 || tick % 5 == 0) {
            fifth.step(snap(tick, at, facing));
            EXPECT_EQ(fifth.eye().at, every.eye().at) << tick;
            EXPECT_EQ(fifth.eye().facing, every.eye().facing) << tick;
        }
    }
}

TEST(CinematicCamera, ChaseWithALongLagAtAHighRateDoesNotDependOnTheStepSizeEither) {
    // A lag of 10 seconds at 500 ticks a second is 5000 ticks, more than any cap of a few
    // thousand ticks: the ship jumps right across the world (and turns right about) at tick 5, and
    // the camera stepped every tick, every 1000th and in one go has to be in the same place at the
    // ticks all three step at, from a long way before it settles to long after.
    const wide::vec far_west{-static_cast<std::int32_t>(reach), -static_cast<std::int32_t>(reach),
                             -static_cast<std::int32_t>(reach)};
    const wide::vec far_east{static_cast<std::int32_t>(reach), static_cast<std::int32_t>(reach),
                             static_cast<std::int32_t>(reach)};
    const auto about = wide::from_angles(std::uint32_t{1} << 31, 0x10000000u, 0x30000000u);
    cinematic_camera every, thousandth, once;
    for (auto* c : {&every, &thousandth, &once})
        c->reset(chase_view(1000, 1000), 0, 500);
    const int last = 100000; // 20 lags, and well past the 8 lags and a bit that count as settled
    for (int tick = 0; tick <= last; ++tick) {
        const bool jumped = tick >= 5;
        const auto at = jumped ? far_east : far_west;
        const auto facing = jumped ? about : wide::identity();
        every.step(snap(tick, at, facing));
        if (tick <= 5 || tick % 1000 == 0)
            thousandth.step(snap(tick, at, facing));
        if (tick <= 5 || tick == 7000 || tick == 49999 || tick == last)
            once.step(snap(tick, at, facing));
        if (tick == 7000 || tick == 49999 || tick == last || (tick % 1000 == 0 && tick > 5)) {
            EXPECT_EQ(thousandth.eye().at, every.eye().at) << tick;
            EXPECT_EQ(thousandth.eye().facing, every.eye().facing) << tick;
        }
        if (tick == 7000 || tick == 49999 || tick == last) {
            EXPECT_EQ(once.eye().at, every.eye().at) << tick;
            EXPECT_EQ(once.eye().facing, every.eye().facing) << tick;
        }
    }
    // And by then it has arrived: it is where a camera fixed to the ship is.
    cinematic_camera fixed;
    fixed.reset(make_view({0, -1000, 300}, {0, 500, 0}), 0, 500);
    fixed.step(snap(last, far_east, about));
    EXPECT_EQ(every.eye().at, fixed.eye().at);
    EXPECT_EQ(every.eye().facing, fixed.eye().facing);
}

TEST(CinematicCamera, ChaseBeginsAgainAtTheShipWhenTheTickGoesBack) {
    // A replay run again without a reset: the tick goes back. The chase starts again from the ship
    // (as at its first step) instead of waiting for the tick to pass the old one.
    cinematic_camera camera, fresh;
    camera.reset(chase_view(100, 100), 0, 70);
    fresh.reset(chase_view(100, 100), 0, 70);
    const auto moved = plus_units(ship_at, 3000, 0, 0);
    camera.step(snap(0));
    for (int tick = 1; tick < 40; ++tick)
        camera.step(snap(tick, moved)); // on its way: still behind the ship
    EXPECT_NE(camera.eye().at, plus_units(moved, 0, -1000, 300));
    camera.step(snap(10, ship_at, heading_east())); // back at tick 10, the ship elsewhere
    fresh.step(snap(10, ship_at, heading_east()));
    EXPECT_EQ(camera.eye().at, fresh.eye().at);
    EXPECT_EQ(camera.eye().facing, fresh.eye().facing);
    // And it goes on from there as a camera started there does.
    for (int tick = 11; tick < 60; ++tick) {
        camera.step(snap(tick, moved, wide::identity()));
        fresh.step(snap(tick, moved, wide::identity()));
        EXPECT_EQ(camera.eye().at, fresh.eye().at) << tick;
        EXPECT_EQ(camera.eye().facing, fresh.eye().facing) << tick;
    }
}

// ---- flyby ------------------------------------------------------------------------------------

namespace {
cinematic_view flyby_view(int ahead, int side, int up, int beyond) {
    cinematic_motion m;
    m.kind = cinematic_motion_kind::flyby;
    m.ahead = ahead;
    m.side = side;
    m.up = up;
    m.replace_beyond = beyond;
    return with_motion(make_view({}), m);
}
} // namespace

TEST(CinematicCamera, FlybyIsPutAheadAndLeftStillUntilTheShipIsTooFar) {
    // 2000 units ahead, 300 to the right, 100 up; replaced beyond 3000 units. The ship flies north
    // (+y) 100 units a tick. The camera is at distance sqrt(300^2 + (2000 - 100 k)^2 + 100^2)
    // after k ticks: 3000 is passed at k = 50 (|2000 - 5000| = 3000), not at k = 49 (2900).
    cinematic_camera camera;
    camera.reset(flyby_view(2000, 300, 100, 3000), 0, 70);
    const wide::vec first = plus_units(ship_at, 300, 2000, 100);
    for (int k = 0; k < 50; ++k) {
        const auto at = plus_units(ship_at, 0, 100 * k, 0);
        camera.step(snap(k, at));
        EXPECT_EQ(camera.eye().at, first) << k;
        // It keeps the ship in the middle of the picture.
        EXPECT_LT(angle_between(col(camera.eye().facing, 1), toward(camera.eye(), at)), 1e-3) << k;
    }
    const auto at50 = plus_units(ship_at, 0, 5000, 0);
    camera.step(snap(50, at50));
    EXPECT_EQ(camera.eye().at, plus_units(at50, 300, 2000, 100));
    // And is still again afterwards.
    camera.step(snap(51, plus_units(at50, 0, 100, 0)));
    EXPECT_EQ(camera.eye().at, plus_units(at50, 300, 2000, 100));
}

TEST(CinematicCamera, FlybyIsPlacedAlongTheShipsAxesAsTheyAre) {
    // A ship facing east: 2000 ahead is +x, 300 to its right is -y.
    cinematic_camera camera;
    camera.reset(flyby_view(2000, 300, 100, 3000), 0, 70);
    camera.step(snap(0, ship_at, heading_east()));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 2000, -300, 100));
    // A camera behind the ship (negative ahead) passes it the other way.
    camera.reset(flyby_view(-1500, 0, 0, 1000), 0, 70);
    camera.step(snap(0, ship_at, heading_east()));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, -1500, 0, 0));
}

TEST(CinematicCamera, FlybyIsPutAgainOnResetAndAtTheFirstStepOnly) {
    cinematic_camera camera;
    camera.reset(flyby_view(2000, 0, 0, 3000), 0, 70);
    camera.step(snap(0));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 0, 2000, 0));
    camera.step(snap(1, plus_units(ship_at, 100, 0, 0)));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 0, 2000, 0));
    camera.reset(flyby_view(2000, 0, 0, 3000), 1, 70);
    camera.step(snap(1, plus_units(ship_at, 100, 0, 0)));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 100, 2000, 0));
}

// ---- ship and target --------------------------------------------------------------------------

TEST(CinematicCamera, ShipAndTargetKeepsBothInView) {
    const std::array<cinematic_point, 5> targets{{{3000, 2000, 0},
                                                  {-20000, 5000, 100},
                                                  {0, 100, 0},
                                                  {1500, -3000, 2000},
                                                  {60000, 60000, 60000}}};
    for (const int fov : {20, 40, 60, 90, 120}) {
        for (const auto& t : targets) {
            auto view = make_view({400, -1500, 300});
            view.frame = cinematic_frame::ship_and_target;
            view.fov = fov;
            cinematic_camera camera;
            camera.reset(view, 0);
            auto s = snap(0);
            s.target = plus_units(ship_at, t.x, t.y, t.z);
            camera.step(s);
            const auto& eye = camera.eye();
            const double to_ship = angle_between(col(eye.facing, 1), toward(eye, ship_at));
            const double to_target = angle_between(col(eye.facing, 1), toward(eye, *s.target));
            EXPECT_LE(to_ship, fov / 2.0) << fov << " " << t.x;
            EXPECT_LE(to_target, fov / 2.0) << fov << " " << t.x;
            // Aimed along the middle of the two.
            EXPECT_NEAR(to_ship, to_target, 1e-3) << fov << " " << t.x;
        }
    }
}

TEST(CinematicCamera, ShipAndTargetDrawsBackOnlyWhenTheyDoNotFit) {
    auto view = make_view({400, -1500, 300});
    view.frame = cinematic_frame::ship_and_target;
    view.fov = 60;
    cinematic_camera camera;
    camera.reset(view, 0);
    auto s = snap(0);
    s.target = plus_units(ship_at, 100, 100, 0); // close: both fit where the view puts the camera
    camera.step(s);
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 400, -1500, 300));
    s.target = plus_units(ship_at, 40000, 0, 0); // far: the camera is drawn back
    camera.step(s);
    EXPECT_GT(std::abs(camera.eye().at.y - ship_at.y) + std::abs(camera.eye().at.x - ship_at.x),
              (400 + 1500) * 256);
}

TEST(CinematicCamera, ShipAndTargetWithNoTargetAimsAtTheViewsPoint) {
    auto view = make_view({0, -1000, 0}, {0, 0, 500});
    view.frame = cinematic_frame::ship_and_target;
    cinematic_camera camera;
    camera.reset(view, 0);
    camera.step(snap(0));
    EXPECT_LT(angle_between(col(camera.eye().facing, 1), unit({0, 1000, 500})), 1e-5);
}

// ---- avoiding hulls ---------------------------------------------------------------------------

namespace {

/// A body of the test: the boxes (corner and size in whole units) and where it stands.
struct body_case {
    std::vector<combat::hit_box> boxes;
    wide::shape shape;
    wide::vec at;
    wide::mat facing = wide::identity();
    bool east = false; ///< whether `facing` is `heading_east()` (the test's own box test uses it)
    bool own = false;
    std::int32_t radius = 0; ///< a sphere if there are no boxes
};

combat::hit_box box(int x, int y, int z, int dx, int dy, int dz) {
    combat::hit_box b;
    b.x = static_cast<std::int16_t>(x);
    b.y = static_cast<std::int16_t>(y);
    b.z = static_cast<std::int16_t>(z);
    b.dx = static_cast<std::int16_t>(dx);
    b.dy = static_cast<std::int16_t>(dy);
    b.dz = static_cast<std::int16_t>(dz);
    return b;
}

body_case make_body(std::vector<combat::hit_box> boxes, wide::vec at, bool own, bool east = false,
                    std::int32_t radius = 0) {
    body_case b;
    b.boxes = std::move(boxes);
    b.shape = wide::shape_of(b.boxes, radius);
    b.at = at;
    b.own = own;
    b.east = east;
    b.facing = east ? heading_east() : wide::identity();
    b.radius = radius;
    return b;
}

std::vector<camera_hull> hulls_of(const std::vector<body_case>& bodies) {
    std::vector<camera_hull> out;
    for (const auto& b : bodies) {
        camera_hull h;
        h.at = b.at;
        h.facing = b.facing;
        h.shape = b.boxes.empty() ? nullptr : &b.shape;
        h.radius = b.radius;
        h.own = b.own;
        out.push_back(h);
    }
    return out;
}

/// Whether the place (fine units) is in the body or nearer to it than the clearance of 4 units the
/// camera keeps, by the test's own arithmetic on whole units.
bool inside(const wide::vec& place, const body_case& b) {
    const double clear = 4.0; // hull_clearance, in whole units
    const double wx = (double(place.x) - b.at.x) / 256, wy = (double(place.y) - b.at.y) / 256,
                 wz = (double(place.z) - b.at.z) / 256;
    // A body facing east has its right along -y and its nose along +x.
    const double lx = b.east ? -wy : wx, ly = b.east ? wx : wy, lz = wz;
    if (b.boxes.empty())
        // (A sphere is held to 2^31 fine units, which is 2^23 whole ones.)
        return std::sqrt(lx * lx + ly * ly + lz * lz) <
               std::min<double>(b.radius, 8388608.0) + clear;
    for (const auto& k : b.boxes)
        if (lx > k.x - clear && lx < k.x + k.dx + clear && ly > k.y - clear &&
            ly < k.y + k.dy + clear && lz > k.z - clear && lz < k.z + k.dz + clear)
            return true;
    return false;
}

bool inside_any(const wide::vec& place, const std::vector<body_case>& bodies) {
    return std::any_of(bodies.begin(), bodies.end(),
                       [&](const body_case& b) { return inside(place, b); });
}

/// The eye the camera makes for a fixed view at `at` (whole units, the ship's axes), with the
/// bodies about, and the view's `avoid_hulls` as given (the ship at `ship`).
wide::vec eye_with(const std::vector<body_case>& bodies, cinematic_point at, bool avoid = true,
                   const wide::vec& ship = ship_at) {
    auto view = make_view(at);
    view.avoid_hulls = avoid;
    cinematic_camera camera;
    camera.reset(view, 0);
    const auto hulls = hulls_of(bodies);
    auto s = snap(0, ship);
    s.hulls = hulls;
    camera.step(s);
    return camera.eye().at;
}

/// How far `p` is from the line through `a` and `b`, in units; `t` is where along it (`a + t (b -
/// a)`) the nearest point is.
double line_gap(const wide::vec& p, const wide::vec& a, const wide::vec& b, double& t) {
    const std::array<double, 3> d{double(b.x) - a.x, double(b.y) - a.y, double(b.z) - a.z};
    const std::array<double, 3> v{double(p.x) - a.x, double(p.y) - a.y, double(p.z) - a.z};
    t = dot(v, d) / dot(d, d);
    const std::array<double, 3> off{v[0] - t * d[0], v[1] - t * d[1], v[2] - t * d[2]};
    return std::sqrt(dot(off, off)) / 256;
}

} // namespace

TEST(CinematicCamera, AvoidHullsLeavesACameraThatIsOutsideAlone) {
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, ship_at, true));
    EXPECT_EQ(eye_with(bodies, {0, -1000, 0}), plus_units(ship_at, 0, -1000, 0));
    // And with the switch off, a camera in the hull stays where it is.
    EXPECT_EQ(eye_with(bodies, {30, 40, -20}, false), plus_units(ship_at, 30, 40, -20));
}

TEST(CinematicCamera, AvoidHullsTakesACameraOutOfTheShipsOwnBoxAlongTheLineFromItsCentre) {
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, ship_at, true));
    const wide::vec start = plus_units(ship_at, 30, 40, -20);
    const auto eye = eye_with(bodies, {30, 40, -20});
    EXPECT_FALSE(inside_any(eye, bodies));
    double t = 0;
    EXPECT_LT(line_gap(eye, ship_at, start, t), 0.5); // on the line from the ship through the start
    EXPECT_GT(t, 1.0);                                // outwards, not back through the ship
}

TEST(CinematicCamera, AvoidHullsTakesACameraAtTheShipsCentreOutsideBehindIt) {
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, ship_at, true));
    const auto eye = eye_with(bodies, {0, 0, 0});
    EXPECT_FALSE(inside_any(eye, bodies));
    // Behind: along -y of the ship, and at least the box's half side (100 units) away.
    EXPECT_EQ(eye.x, ship_at.x);
    EXPECT_EQ(eye.z, ship_at.z);
    EXPECT_LT(eye.y, ship_at.y - 100 * 256);
    // The same for a ship facing east: behind it is -x.
    bodies[0] = make_body({box(-100, -100, -100, 200, 200, 200)}, ship_at, true, true);
    cinematic_camera camera;
    auto view = make_view({0, 0, 0});
    view.avoid_hulls = true;
    camera.reset(view, 0);
    const auto hulls = hulls_of(bodies);
    auto s = snap(0, ship_at, heading_east());
    s.hulls = hulls;
    camera.step(s);
    EXPECT_FALSE(inside_any(camera.eye().at, bodies));
    EXPECT_LT(camera.eye().at.x, ship_at.x - 100 * 256);
}

TEST(CinematicCamera, AvoidHullsTakesACameraOutOfAnotherBodyTowardsTheShip) {
    // A wall 400 units wide, 2000 units to the ship's right; the camera is inside it.
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, ship_at, true));
    bodies.push_back(make_body({box(-200, -500, -500, 400, 1000, 1000)},
                               plus_units(ship_at, 2000, 0, 0), false));
    const wide::vec start = plus_units(ship_at, 1900, -100, 0);
    const auto eye = eye_with(bodies, {1900, -100, 0});
    EXPECT_FALSE(inside_any(eye, bodies));
    double t = 0;
    EXPECT_LT(line_gap(eye, start, ship_at, t), 0.5); // on the line to the ship...
    EXPECT_GT(t, 0.0);                                // ...towards it...
    // ...and it stops just outside the wall's near face (1800 units to the right), by the
    // clearance of 4 units and 2 more.
    EXPECT_LE(eye.x, ship_at.x + 1796 * 256);
    EXPECT_GE(eye.x, ship_at.x + 1793 * 256);
}

TEST(CinematicCamera, AvoidHullsGoesOutwardsWhenTheLineToTheShipIsBlocked) {
    // The ship is inside a large sphere of another body, and so is the camera: the way to the ship
    // does not lead out, so the camera is taken out along the line from the ship.
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, ship_at, true));
    bodies.push_back(make_body({}, plus_units(ship_at, 100, 0, 0), false, false, 3000));
    const auto eye = eye_with(bodies, {500, 500, 200});
    EXPECT_FALSE(inside_any(eye, bodies));
    const auto d = std::sqrt(std::pow(double(eye.x) - bodies[1].at.x, 2) +
                             std::pow(double(eye.y) - bodies[1].at.y, 2) +
                             std::pow(double(eye.z) - bodies[1].at.z, 2));
    EXPECT_GE(d, 3000.0 * 256);
}

namespace {
/// A ship (a box 200 units on a side) 2 units under a wall as large as a station (20,000 units
/// across and high), with the ship's own box at `ship`.
std::vector<body_case> ship_under_a_wall(const wide::vec& ship) {
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, ship, true));
    bodies.push_back(make_body({box(-10000, -10000, 102, 20000, 20000, 20000)}, ship_at, false));
    return bodies;
}

double units_apart(const wide::vec& a, const wide::vec& b) {
    return std::sqrt(std::pow(double(a.x) - b.x, 2) + std::pow(double(a.y) - b.y, 2) +
                     std::pow(double(a.z) - b.z, 2)) /
           256;
}

/// How far (units) `eye` is out along the ship's own axes from the middle of a ship at `ship`
/// turned `facing`: the largest of the three; a ship's box 200 units on a side and the clearance
/// of 4 units leave the camera out of it where this is at least 104.
double out_along_axes(const wide::vec& eye, const wide::vec& ship,
                      const wide::mat& facing = wide::identity()) {
    const auto local = wide::unrotate(facing, wide::vec64{std::int64_t{eye.x} - ship.x,
                                                          std::int64_t{eye.y} - ship.y,
                                                          std::int64_t{eye.z} - ship.z});
    return std::max(
               {std::abs(double(local.x)), std::abs(double(local.y)), std::abs(double(local.z))}) /
           256;
}
} // namespace

TEST(CinematicCamera, AvoidHullsFindsAFreePlaceNearAShipThatIsAgainstAWall) {
    // The camera is behind and above the ship, in the wall; the line to the ship leaves the wall
    // only inside the ship's own box (the wall is 2 units over it, within the clearance). It is
    // not taken out through the wall (20,000 units) nor beyond it: it is put on the ship's side of
    // the wall, as far from the ship as the view has it and no further than that and the ship's
    // size, with nothing between it and the ship.
    const auto bodies = ship_under_a_wall(ship_at);
    const auto eye = eye_with(bodies, {0, -200, 1000});
    EXPECT_FALSE(inside_any(eye, bodies));
    EXPECT_LE(eye.z, ship_at.z + 98 * 256) << "under the wall, with the ship";
    EXPECT_LE(units_apart(eye, ship_at), 1020.0 + 200.0);
    EXPECT_GE(out_along_axes(eye, ship_at), 104.0) << "out of the ship's own box";
}

TEST(CinematicCamera, AvoidHullsMovesTheCameraWithAShipThatSlidesAlongAWall) {
    // The ship slides along under the wall, 3 units a step: the camera keeps to it, moving as
    // much as the ship does, never in either hull.
    wide::vec last{};
    for (int step = 0; step < 60; ++step) {
        const auto ship = plus_units(ship_at, 0, 3 * step, 0);
        const auto bodies = ship_under_a_wall(ship);
        const auto eye = eye_with(bodies, {0, -200, 1000}, true, ship);
        EXPECT_FALSE(inside_any(eye, bodies)) << step;
        EXPECT_LE(units_apart(eye, ship), 1220.0) << step;
        if (step > 0) {
            EXPECT_LE(units_apart(eye, last), 3.0 + 1.0) << step;
        }
        last = eye;
    }
}

namespace {
/// A fixed view's camera stepped tick by tick about a ship (a box 200 units on a side) at
/// `ship`, turned `facing`, beside a wall (a box of `wall`, unturned, from the test's ship place).
struct walled_camera {
    explicit walled_camera(cinematic_point at) {
        auto view = make_view(at);
        view.avoid_hulls = true;
        camera.reset(view, 0);
    }
    wide::vec step(const wide::vec& ship, const wide::mat& facing, const combat::hit_box& wall,
                   std::vector<combat::hit_box> own = {box(-100, -100, -100, 200, 200, 200)},
                   std::vector<camera_hull> more = {}) {
        own_boxes = std::move(own);
        wall_boxes = {wall};
        own_shape = wide::shape_of(own_boxes, 0);
        wall_shape = wide::shape_of(wall_boxes, 0);
        hulls = {camera_hull{ship, facing, &own_shape, 0, true},
                 camera_hull{wall_at, wide::identity(), &wall_shape, 0, false}};
        hulls.insert(hulls.end(), more.begin(), more.end());
        auto s = snap(tick++, ship, facing);
        s.hulls = hulls;
        camera.step(s);
        return camera.eye().at;
    }
    cinematic_camera camera;
    int tick = 0;
    wide::vec wall_at = ship_at; ///< where the wall's boxes are measured from
    std::vector<combat::hit_box> own_boxes, wall_boxes;
    wide::shape own_shape, wall_shape;
    std::vector<camera_hull> hulls;
};

/// A turn of `degrees` about the up axis, as a heading.
wide::mat yawed(double degrees) {
    return wide::from_angles(
        static_cast<std::uint32_t>(std::llround(degrees / 360.0 * 4294967296.0)), 0, 0);
}

/// The wall 2 units over the ship's box (at the test's ship place): 20,000 units on a side.
const combat::hit_box wall_over = box(-10000, -10000, 102, 20000, 20000, 20000);
} // namespace

TEST(CinematicCamera, AvoidHullsPutsTheCameraOutAlongTheShipsOwnAxesHoweverItIsTurned) {
    // Under the wall, the view's place above and behind the ship is in it: the camera is put out
    // behind the ship (its own -y), level, whatever its heading; a way rounded to the world's
    // axes would put it out 20 to 45 degrees off that.
    for (const double heading : {0.0, 20.0, 37.0, 60.0, 143.0}) {
        walled_camera c({0, -200, 1000});
        const auto facing = yawed(heading);
        const auto eye = c.step(ship_at, facing, wall_over);
        const double dx = (double(eye.x) - ship_at.x) / 256, dy = (double(eye.y) - ship_at.y) / 256,
                     dz = (double(eye.z) - ship_at.z) / 256;
        // The ship's behind in the world: its -y turned by the heading (+x is to the right).
        const auto back = wide::rotate(facing, wide::vec64{0, -(std::int64_t{1} << 30), 0});
        const double bx = double(back.x) / 1073741824.0, by = double(back.y) / 1073741824.0;
        const double across = std::sqrt(dx * dx + dy * dy);
        ASSERT_GT(across, 100.0) << heading;
        const double off = std::acos(std::clamp((dx * bx + dy * by) / across, -1.0, 1.0)) * 180.0 /
                           3.14159265358979;
        EXPECT_LT(off, 1.0) << heading << " degrees: out " << off << " degrees from behind";
        EXPECT_LE(dz, 98.0) << heading;
        EXPECT_GE(out_along_axes(eye, ship_at, facing), 104.0) << heading;
    }
}

TEST(CinematicCamera, AvoidHullsTurnsTheCameraWithAShipThatTurnsUnderAWall) {
    // The ship turns slowly through 60 degrees under the wall, half a degree a step: the camera
    // goes round with it, a step of about the arc of half a degree at its distance (9 units).
    walled_camera c({0, -200, 1000});
    wide::vec last{};
    double most = 0;
    for (int step = 0; step <= 120; ++step) {
        const auto eye = c.step(ship_at, yawed(step * 0.5), wall_over);
        if (step > 0)
            most = std::max(most, units_apart(eye, last));
        last = eye;
    }
    EXPECT_LT(most, 12.0);
}

TEST(CinematicCamera, AvoidHullsKeepsTheCameraStillAsAShipRocksAgainstAWall) {
    // The ship rocks up and down by a unit a step against the wall over it (from 2 units under it
    // to 3 units over its clearance, so that the line to the view's place leaves the wall now
    // outside the ship's own hull, now inside it): the camera moves a few units a step, and does
    // not go to and fro between the wall over the ship and the place behind it.
    walled_camera c({0, -200, 1000});
    const combat::hit_box wall = box(-10000, -10000, 108, 20000, 20000, 20000);
    const std::array<int, 8> rocking{0, 1, 2, 3, 2, 1, 0, -1};
    wide::vec last{};
    double most = 0;
    for (int step = 0; step < 80; ++step) {
        const auto ship = plus_units(ship_at, 0, 0, rocking[static_cast<std::size_t>(step) % 8]);
        const auto eye = c.step(ship, wide::identity(), wall);
        if (step > 0) {
            most = std::max(most, units_apart(eye, last));
        }
        last = eye;
    }
    EXPECT_LT(most, 12.0);
}

TEST(CinematicCamera, AvoidHullsTakesTheCameraAsideAsAShipFliesNoseFirstIntoAWall) {
    // A view ahead of the ship and above (as a bow's), and a wall ahead: the ship flies at it 2
    // units a step until it is against it. The camera, pulled in to the wall, goes aside as the
    // ship comes up to it, a little at each step (no step more than a tenth of the ship's length,
    // 20 units, beyond its own 2), and is never in the wall or the ship; once the ship's hull
    // meets the wall the way the camera was on is shut, and it cuts once to another.
    walled_camera c({0, 1500, 300});
    const combat::hit_box wall = box(-10000, 1000, -10000, 20000, 20000, 20000);
    wide::vec last{};
    int long_steps = 0;
    for (int step = 0; step < 450; ++step) {
        const int y = std::min(2 * step, 1000 - 100 - 6);
        const auto ship = plus_units(ship_at, 0, y, 0);
        const auto eye = c.step(ship, wide::identity(), wall);
        const double wy = (double(eye.y) - ship_at.y) / 256;
        EXPECT_LE(wy, 996.0) << step << ": out of the wall";
        EXPECT_GE(out_along_axes(eye, ship), 104.0) << step << ": out of the ship";
        if (step > 0)
            long_steps += units_apart(eye, last) > 2.0 + 20.0;
        last = eye;
    }
    EXPECT_LE(long_steps, 1);
}

TEST(CinematicCamera, AvoidHullsDoesNotGoThroughAThinWallTheShipFliesAt) {
    // As above, with a wall 300 units thick, far less than the view's distance: the view's place
    // comes out on its far side while the ship is still 500 units short of it. The camera, held
    // short of the wall by then, stays on the ship's side of it, and does not cut through. Flown
    // back from it, the ship has the view's place again once the wall is not between them, which
    // the camera goes to at 32 units a step and not at once.
    walled_camera c({0, 1500, 300});
    const combat::hit_box wall = box(-10000, 1000, -10000, 20000, 300, 20000);
    wide::vec last{};
    int long_steps = 0;
    for (int step = 0; step < 430; ++step) {
        const auto ship = plus_units(ship_at, 0, 2 * step - 600, 0);
        const auto eye = c.step(ship, wide::identity(), wall);
        EXPECT_LE((double(eye.y) - ship_at.y) / 256, 996.0) << step << ": this side of the wall";
        EXPECT_GE(out_along_axes(eye, ship), 104.0) << step << ": out of the ship";
        if (step > 0)
            long_steps += units_apart(eye, last) > 2.0 + 20.0;
        last = eye;
    }
    EXPECT_EQ(long_steps, 0);
    // (Set down where the view's place is 200 units short of the wall.)
    const auto clear = plus_units(ship_at, 0, -700, 0);
    const auto wanted = plus_units(clear, 0, 1500, 300);
    double off = units_apart(c.step(clear, wide::identity(), wall), wanted);
    EXPECT_GT(off, 100.0);
    for (int step = 0; step < 80 && off > 0; ++step) {
        const double now = units_apart(c.step(clear, wide::identity(), wall), wanted);
        EXPECT_NEAR(off - now, std::min(off, 32.0), 0.1) << step;
        off = now;
    }
    EXPECT_EQ(c.step(clear, wide::identity(), wall), wanted);
}

TEST(CinematicCamera, AvoidHullsForgetsTheWayAboutTheShipWhenTheViewIsChosenAgain) {
    // A camera that has been put out about a ship (behind it and to its right, for a view there)
    // and then chosen again (for a view behind) stands as a new one does: it does not keep to the
    // way it took before.
    walled_camera used({300, -300, 1000});
    for (int step = 0; step < 30; ++step)
        used.step(plus_units(ship_at, 0, 0, step % 3), yawed(step), wall_over);
    auto view = make_view({0, -200, 1000});
    view.avoid_hulls = true;
    used.camera.reset(view, 0);
    used.tick = 0;
    walled_camera fresh({0, -200, 1000});
    EXPECT_EQ(used.step(ship_at, yawed(37), wall_over), fresh.step(ship_at, yawed(37), wall_over));
}

TEST(CinematicCamera, AvoidHullsLeavesTheCameraOutOfAHullBeyondTheSearchAboutTheShip) {
    // The ship (a box 200 units on a side) is wrapped on every side, 3 units off, by a hull 380
    // units thick, and a sphere of 100 units stands 580 units behind it: the view's place is in
    // the ship and every way out is a march through the wrapping, which can end beyond the reach
    // the free place is searched in. The camera still ends out of every hull given.
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, ship_at, true));
    const int o = 103, t = 380, l = 3000;
    bodies.push_back(
        make_body({box(o, -l, -l, t, 2 * l, 2 * l), box(-o - t, -l, -l, t, 2 * l, 2 * l),
                   box(-l, o, -l, 2 * l, t, 2 * l), box(-l, -o - t, -l, 2 * l, t, 2 * l),
                   box(-l, -l, o, 2 * l, 2 * l, t), box(-l, -l, -o - t, 2 * l, 2 * l, t)},
                  ship_at, false));
    bodies.push_back(make_body({}, plus_units(ship_at, 0, -580, 0), false, false, 100));
    const auto eye = eye_with(bodies, {0, -110, 20});
    EXPECT_FALSE(inside_any(eye, bodies))
        << (double(eye.x) - ship_at.x) / 256 << " " << (double(eye.y) - ship_at.y) / 256 << " "
        << (double(eye.z) - ship_at.z) / 256;
}

TEST(CinematicCamera, AvoidHullsKeepsTheCameraOutOfEveryHullAndNearTheShipForManyShipsAndViews) {
    // Ships of one or two boxes, turning, rolling and flying past a few boxes and another body,
    // each with a fixed view, an orbit, a fly-by, a drift or a chase about it (a fixed set of
    // cases, whole numbers from a fixed seed), half of them about the middle of the world and half
    // near its edge, every fourth among hulls as large as a station's. At every step the camera is
    // out of every box (near the edge too, where a place can lie beyond it before it is held in);
    // and among the smaller hulls it is never further from the ship than the view's place has been
    // in the last 200 steps and three times the ship's size (the furthest a free place about it
    // can be, out through what is against it).
    std::mt19937 rng(20261216);
    const auto pick = [&](int low, int high) {
        return low + static_cast<int>(rng() % static_cast<std::uint32_t>(high - low + 1));
    };
    int beyond = 0, inside = 0;
    // (Half of them about the middle of the world, and half 1,500 units in from its edge on two
    // axes, where a place the camera is taken to can lie beyond the edge before it is held in.)
    const std::int32_t edge = (std::int32_t{1} << 30) + (std::int32_t{1} << 29) - 1500 * 256;
    for (int run = 0; run < 3000; ++run) {
        const wide::vec origin = run % 2 == 0 ? ship_at : wide::vec{edge, ship_at.y, edge};
        auto view = make_view({pick(-2000, 2000), pick(-2000, 2000), pick(-1500, 1500)});
        switch (pick(0, 4)) {
        case 1:
            view.motion.kind = cinematic_motion_kind::orbit;
            view.motion.degrees_per_second = pick(-180, 180) | 1;
            break;
        case 2:
            view.motion.kind = cinematic_motion_kind::flyby;
            view.motion.ahead = pick(-3000, 3000);
            view.motion.side = pick(-800, 800);
            view.motion.up = pick(-800, 800);
            view.motion.replace_beyond = pick(500, 6000);
            break;
        case 3:
            view.motion.kind = cinematic_motion_kind::drift;
            view.motion.to = {pick(-2000, 2000), pick(-2000, 2000), pick(-2000, 2000)};
            view.motion.seconds = pick(1, 4);
            break;
        case 4:
            view.motion.kind = cinematic_motion_kind::chase;
            break;
        default:
            break;
        }
        view.avoid_hulls = true;
        auto open_view = view;
        open_view.avoid_hulls = false;
        cinematic_camera camera, open;
        camera.reset(view, 0);
        open.reset(open_view, 0);
        const int half = pick(5, 200);
        std::vector<combat::hit_box> own{box(-half, -half, -half, 2 * half, 2 * half, 2 * half)};
        if (pick(0, 9) < 4)
            own = {box(-half / 2, -2 * half, -half / 3, half, 4 * half, 2 * half / 3 + 1),
                   box(-2 * half, -half / 5, -half / 8, 4 * half, 2 * half / 5 + 1, half / 4 + 1)};
        const int most = run % 4 == 3 ? 20000 : 3000;
        std::vector<combat::hit_box> boxes;
        for (int i = pick(1, 6); i > 0; --i) {
            // (Up to 20,000 units on a side for every fourth run: hulls as large as a station's.)
            const int sx = pick(50, most), sy = pick(50, most), sz = pick(50, most);
            boxes.push_back(box(pick(-6000, 6000) - sx / 2, pick(-2000, 20000) - sy / 2,
                                pick(-6000, 6000) - sz / 2, sx, sy, sz));
        }
        const int other_half = pick(10, 300);
        const std::vector<combat::hit_box> other{box(
            -other_half, -other_half, -other_half, 2 * other_half, 2 * other_half, 2 * other_half)};
        const auto own_shape = wide::shape_of(own, 0), boxes_shape = wide::shape_of(boxes, 0),
                   other_shape = wide::shape_of(other, 0);
        const int speed = pick(0, 300), heading = pick(-180, 180), pitch = pick(-60, 60),
                  swing = pick(0, 120), rate = pick(5, 150);
        const wide::vec other_at =
            plus_units(origin, pick(-3000, 3000), pick(-1000, 15000), pick(-3000, 3000));
        const double size = own_shape.bound / 256.0;
        std::vector<double> view_far;
        for (int step = 0; step < 300; ++step) {
            const auto ship = plus_units(origin, 0, std::int64_t{speed} * step, 0);
            const double turn = std::sin(step * rate / 1000.0);
            const auto degrees = [](double d) {
                return static_cast<std::uint32_t>(std::llround(d / 360.0 * 4294967296.0));
            };
            const auto facing =
                wide::from_angles(degrees(heading + swing * turn),
                                  degrees(pitch + swing * turn / 2), degrees(swing * turn * 0.3));
            const std::vector<camera_hull> hulls{
                camera_hull{ship, facing, &own_shape, 0, true},
                camera_hull{origin, wide::identity(), &boxes_shape, 0, false},
                camera_hull{other_at, wide::identity(), &other_shape, 0, false}};
            auto s = snap(step, ship, facing);
            s.hulls = hulls;
            camera.step(s);
            open.step(snap(step, ship, facing));
            const auto eye = camera.eye().at, wanted = open.eye().at;
            // Out of every box (the ship's own in its axes, the others as they stand).
            const auto in_boxes = [&](const wide::shape& shape, const wide::vec& at,
                                      const wide::mat& turned) {
                const auto v = wide::unrotate(turned, wide::vec64{std::int64_t{eye.x} - at.x,
                                                                  std::int64_t{eye.y} - at.y,
                                                                  std::int64_t{eye.z} - at.z});
                for (const auto& b : shape.boxes)
                    if (std::abs(v.x - b.centre.x) < b.half.x &&
                        std::abs(v.y - b.centre.y) < b.half.y &&
                        std::abs(v.z - b.centre.z) < b.half.z)
                        return true;
                return false;
            };
            inside += in_boxes(own_shape, ship, facing) ||
                      in_boxes(boxes_shape, origin, wide::identity()) ||
                      in_boxes(other_shape, other_at, wide::identity());
            view_far.push_back(units_apart(wanted, ship));
            const auto from = view_far.size() > 200 ? view_far.end() - 200 : view_far.begin();
            const double farthest = *std::max_element(from, view_far.end());
            // (Among the large hulls the camera can have to be taken out beyond them all, the
            // last of the ways out: this is for the others.)
            beyond += most == 3000 && units_apart(eye, ship) > farthest + 3 * size + 8;
        }
    }
    EXPECT_EQ(inside, 0);
    EXPECT_EQ(beyond, 0) << "the camera never further out than the places the hulls give";
}

TEST(CinematicCamera, AvoidHullsKeepsTheCameraStillAsAShipRocksBesideAThinWall) {
    // A ship rocks a unit each way, beam on to a wall 5 units off its side, with a view out to
    // that side whose place is just at the wall's far face: as the ship rocks the place goes in and
    // out of the wall. The camera stays where it is (moving as the ship does), out of the wall,
    // and does not go to and fro between that place and one beside the ship (425 units for a tug
    // and a wall 400 thick, 1,514 for a wall of 1,500, 365 for a hornet and a wall of 300). And
    // where the place is about as deep in the wall as is only just in (16 units along the line
    // from the ship, here from 14 to 17), it does not go to and fro either, after the first steps
    // (426 units).
    struct wall_case {
        int thick, half_beam, view_x;
        std::vector<combat::hit_box> own;
    };
    const std::vector<wall_case> cases{{400, 100, 509, {box(-100, -520, -60, 200, 1040, 120)}},
                                       {1500, 100, 1609, {box(-100, -520, -60, 200, 1040, 120)}},
                                       {300, 40, 349, {box(-40, -100, -20, 80, 200, 40)}},
                                       {400, 100, 495, {box(-100, -520, -60, 200, 1040, 120)}}};
    for (const auto& w : cases) {
        const std::vector<combat::hit_box> wall{box(0, -16000, -16000, w.thick, 32000, 32000)};
        const auto own_shape = wide::shape_of(w.own, 0), wall_shape = wide::shape_of(wall, 0);
        auto view = make_view({w.view_x, -200, 150});
        view.avoid_hulls = true;
        cinematic_camera camera;
        camera.reset(view, 0);
        wide::vec last{};
        double most = 0;
        for (int step = 0; step < 200; ++step) {
            // (The ship 5 units off the wall, a unit nearer or further at each step.)
            const std::int32_t x = -(w.half_beam + 5) * 256 + (step % 2 == 1 ? 256 : -256);
            const wide::vec ship{x, 0, 0};
            const std::vector<camera_hull> hulls{
                camera_hull{ship, wide::identity(), &own_shape, 0, true},
                camera_hull{wide::vec{}, wide::identity(), &wall_shape, 0, false}};
            auto s = snap(step, ship);
            s.hulls = hulls;
            camera.step(s);
            const auto eye = camera.eye().at;
            EXPECT_FALSE(eye.x > -4 * 256 && eye.x < (w.thick + 4) * 256) << w.thick << " " << step;
            if (step > 2)
                most = std::max(most, units_apart(eye, last));
            last = eye;
        }
        EXPECT_LT(most, 4.0) << w.thick;
    }
}

TEST(CinematicCamera, AvoidHullsKeepsToOneWayAboutTheShipWhileItServes) {
    // Under the wall, the camera is put out behind the ship; a small box that comes and goes
    // ahead of it on the way out behind and to the right makes that way, cut short, nearer to the
    // view's place than straight behind by less than the ship's size, at every other step. The
    // camera keeps to the way it took and does not move.
    const std::vector<combat::hit_box> block{box(470, -520, -25, 50, 50, 50)};
    const auto block_shape = wide::shape_of(block, 0);
    const camera_hull blocker{ship_at, wide::identity(), &block_shape, 0, false};
    walled_camera c({0, -200, 1000});
    const std::vector<combat::hit_box> own{box(-100, -100, -100, 200, 200, 200)};
    const auto first = c.step(ship_at, wide::identity(), wall_over, own);
    double most = 0;
    for (int step = 1; step < 40; ++step) {
        const auto eye =
            c.step(ship_at, wide::identity(), wall_over, own,
                   step % 2 == 1 ? std::vector<camera_hull>{blocker} : std::vector<camera_hull>{});
        most = std::max(most, units_apart(eye, first));
    }
    EXPECT_LT(most, 1.0);
}

TEST(CinematicCamera, AvoidHullsTakesTheCameraOutOfEveryBoxOfAShipWhoseBoxesOverlap) {
    // The ship is two boxes that overlap, the second reaching on behind the first: out behind
    // the ship, the way leaves the first box inside the second. The camera is still put out
    // behind it, clear of both, and not along another way for want of a place clear of the ship.
    walled_camera c({0, -200, 1000});
    const std::vector<combat::hit_box> two{box(-100, -100, -100, 200, 200, 200),
                                           box(-60, -300, -60, 120, 260, 120)};
    const auto eye = c.step(ship_at, wide::identity(), wall_over, two);
    EXPECT_EQ(eye.x, ship_at.x) << "straight behind";
    EXPECT_LT(eye.y, ship_at.y - 304 * 256) << "clear of the second box";
    EXPECT_LE(eye.z, ship_at.z + 98 * 256);
}

TEST(CinematicCamera, AvoidHullsIsNotMisledByASphereAtTheFarCornerOfTheWorld) {
    // A small sphere at the far corner of the world, more than 3 * 10^9 fine units off (the
    // square of that distance does not hold in 64 bits), changes nothing for a ship under a wall
    // at the near corner (the camera, in the wall, is put just under it, on the line to the
    // ship), nor for one against it.
    const std::int32_t corner = std::int32_t{3} << 29;
    const wide::vec near_corner{-corner + 30000 * 256, -corner + 30000 * 256,
                                -corner + 30000 * 256};
    for (const int under : {102, 600}) {
        const combat::hit_box wall = box(-10000, -10000, under, 20000, 20000, 20000);
        walled_camera alone({0, -200, 1000}), with({0, -200, 1000});
        const auto moved_wall = [&](walled_camera& c, std::vector<camera_hull> more) {
            c.wall_at = near_corner; // (the wall over the ship there)
            return c.step(near_corner, wide::identity(), wall,
                          {box(-100, -100, -100, 200, 200, 200)}, std::move(more));
        };
        const wide::vec far_corner{corner, corner, corner};
        const auto a = moved_wall(alone, {});
        const auto b =
            moved_wall(with, {camera_hull{far_corner, wide::identity(), nullptr, 50, false}});
        EXPECT_EQ(a, b) << under;
    }
}

TEST(CinematicCamera, AvoidHullsKnowsATurnedBodyAndASphere) {
    std::vector<body_case> bodies;
    // The ship faces east; its box lies off to its right and ahead (a body that is not centred).
    bodies.push_back(make_body({box(50, 100, -50, 400, 100, 100)}, ship_at, true, true));
    // A sphere of 500 units, 2000 units ahead of the ship.
    bodies.push_back(make_body({}, plus_units(ship_at, 2000, 0, 0), false, false, 500));
    for (const cinematic_point at : {cinematic_point{150, 150, 0},
                                     {400, 130, 10},
                                     {0, 0, 0},
                                     {2000, 0, 100},
                                     {1700, 100, 0}}) {
        auto view = make_view(at);
        view.avoid_hulls = true;
        cinematic_camera camera;
        camera.reset(view, 0);
        const auto hulls = hulls_of(bodies);
        auto s = snap(0, ship_at, heading_east());
        s.hulls = hulls;
        camera.step(s);
        EXPECT_FALSE(inside_any(camera.eye().at, bodies)) << at.x << " " << at.y;
    }
}

TEST(CinematicCamera, AvoidHullsEndsOutsideEveryBodyForManyInputs) {
    std::vector<body_case> bodies;
    bodies.push_back(make_body(
        {box(-120, -300, -80, 240, 600, 160), box(-300, -50, -20, 600, 100, 40)}, ship_at, true));
    bodies.push_back(
        make_body({box(-400, -400, -400, 800, 800, 800)}, plus_units(ship_at, 900, 900, 0), false));
    bodies.push_back(make_body({}, plus_units(ship_at, -700, 200, 100), false, false, 450));
    bodies.push_back(make_body({box(-50, -50, -50, 100, 100, 100)}, plus_units(ship_at, 0, 0, 600),
                               false, true));
    std::uint32_t state = 12345;
    const auto next = [&](int span) {
        state = state * 1664525u + 1013904223u;
        return static_cast<int>((state >> 8) % static_cast<unsigned>(2 * span + 1)) - span;
    };
    int moved = 0;
    for (int i = 0; i < 400; ++i) {
        const cinematic_point at{next(1500), next(1500), next(800)};
        const auto eye = eye_with(bodies, at);
        EXPECT_FALSE(inside_any(eye, bodies)) << i << ": " << at.x << " " << at.y << " " << at.z;
        moved += eye != plus_units(ship_at, at.x, at.y, at.z);
    }
    EXPECT_GT(moved, 20); // the inputs did put the camera in a body now and then
}

namespace {

void expect_world(const wide::vec& at) {
    EXPECT_LE(std::abs(std::int64_t{at.x}), reach);
    EXPECT_LE(std::abs(std::int64_t{at.y}), reach);
    EXPECT_LE(std::abs(std::int64_t{at.z}), reach);
}

/// The eye of a fixed view at `at` (whole units, the ship's axes) for a ship at `ship` with the
/// attitude `facing`, with the bodies about.
wide::vec eye_of_ship(const std::vector<body_case>& bodies, cinematic_point at, wide::vec ship,
                      wide::mat facing) {
    auto view = make_view(at);
    view.avoid_hulls = true;
    cinematic_camera camera;
    camera.reset(view, 0);
    const auto hulls = hulls_of(bodies);
    auto s = snap(0, ship, facing);
    s.hulls = hulls;
    camera.step(s);
    expect_world(camera.eye().at);
    return camera.eye().at;
}

} // namespace

TEST(CinematicCamera, AvoidHullsEndsOutsideEvenWhenTheWorldsEdgeIsInTheWay) {
    // The ship is 50 units from the world's east edge (reach), facing east, in a box of half side
    // 100; the view is 50 units ahead of its centre, which is at the edge. The way out along the
    // line from the ship, to +x, ends beyond the edge, and holding it in the world would put it
    // back in the box: it has to go the other way instead.
    const wide::vec ship{static_cast<std::int32_t>(reach - 50 * 256), 0, 0};
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, ship, true, true));
    for (const cinematic_point at : {cinematic_point{0, 50, 0},
                                     {0, 20, 10},
                                     {0, 99, 0},
                                     {0, 150, 0},
                                     {30, 60, -30},
                                     {0, 0, 0}}) {
        const auto eye = eye_of_ship(bodies, at, ship, heading_east());
        EXPECT_FALSE(inside_any(eye, bodies)) << at.x << " " << at.y << " " << at.z;
    }
    // The same at the world's other edges, and with another body about as well.
    const std::array<wide::vec, 3> places{{{-static_cast<std::int32_t>(reach - 30 * 256), 0, 0},
                                           {0, static_cast<std::int32_t>(reach - 10 * 256), 0},
                                           {0, 0, -static_cast<std::int32_t>(reach - 70 * 256)}}};
    for (const auto& at_edge : places) {
        std::vector<body_case> two;
        two.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, at_edge, true, true));
        two.push_back(make_body({}, plus_units(at_edge, 0, 0, 40), false, false, 150));
        for (const cinematic_point at :
             {cinematic_point{0, 50, 0}, {40, 0, 30}, {0, -60, 0}, {-70, 0, 0}, {0, 0, 80}}) {
            const auto eye = eye_of_ship(two, at, at_edge, heading_east());
            EXPECT_FALSE(inside_any(eye, two)) << at.x << " " << at.y << " " << at.z;
        }
    }
}

TEST(CinematicCamera, AvoidHullsTakesTheCameraTheOtherWayFromAHugeSphereAtTheWorldsEdge) {
    // A sphere of the largest radius (2^31 fine units, a bit more than the world's half width)
    // centred on a ship by the east edge: outwards from the ship is the way out only to the world's
    // edge, which is still inside the sphere, but the world's far side is outside it.
    const wide::vec ship{static_cast<std::int32_t>(reach - 1000 * 256), 0, 0};
    std::vector<body_case> bodies;
    bodies.push_back(make_body({}, ship, false, false, std::numeric_limits<std::int32_t>::max()));
    const auto eye = eye_of_ship(bodies, {5000, 0, 0}, ship, wide::identity());
    EXPECT_FALSE(inside_any(eye, bodies));
    EXPECT_LT(eye.x, ship.x);
}

TEST(CinematicCamera, AvoidHullsCannotLeaveAHugeSphereThatHoldsTheWholeWorldAroundTheShip) {
    // The same sphere with the ship in the middle of the world: there is no place of the world
    // outside it along the line from the ship, either way (a line along an axis, here). The camera
    // stays inside it, held in the world, and the picture is still made.
    std::vector<body_case> bodies;
    bodies.push_back(
        make_body({}, wide::vec{}, false, false, std::numeric_limits<std::int32_t>::max()));
    const auto eye = eye_of_ship(bodies, {0, -1000, 0}, wide::vec{}, wide::identity());
    EXPECT_TRUE(inside_any(eye, bodies));
    EXPECT_EQ(eye.x, 0);
    EXPECT_EQ(eye.z, 0);
    EXPECT_EQ(eye.y, -static_cast<std::int32_t>(reach)); // at the world's edge, behind the ship
}

// ---- the shake --------------------------------------------------------------------------------

TEST(CinematicCamera, ShakeWobblesTheAttitudeByAFixedTable) {
    auto view = make_view({0, -1000, 0});
    view.shake = 100;
    cinematic_camera calm, shaken;
    calm.reset(view, 0);
    shaken.reset(view, 0);
    auto s = snap(0);
    calm.step(s);
    // No blow: no wobble. Place never wobbles.
    shaken.step(s);
    EXPECT_EQ(shaken.eye().facing, calm.eye().facing);
    s.blow = 256;
    shaken.step(s);
    EXPECT_EQ(shaken.eye().at, calm.eye().at);
    EXPECT_NE(shaken.eye().facing, calm.eye().facing);
    // The first yaw is 3 quarters of 91 units of 65536 to the turn (half a degree): the nose goes
    // that far to the right of +y, and no more than half a degree and a bit in all.
    const double yaw = 91.0 * 3 / 4 * 360 / 65536;
    EXPECT_NEAR(col(shaken.eye().facing, 1)[0], std::sin(yaw * pi / 180), 2e-4);
    EXPECT_LT(angle_between(col(shaken.eye().facing, 1), col(calm.eye().facing, 1)), 0.6);
    // The same wobble again 8 ticks on (the table has 8 entries) and no two in a row the same.
    auto at_tick = [&](int tick, int blow) {
        cinematic_camera c;
        c.reset(view, 0);
        auto t = snap(tick);
        t.blow = blow;
        c.step(t);
        return c.eye().facing;
    };
    EXPECT_EQ(at_tick(8, 256), at_tick(0, 256));
    EXPECT_EQ(at_tick(21, 256), at_tick(5, 256));
    EXPECT_NE(at_tick(1, 256), at_tick(0, 256));
    // Half the blow is half the wobble; a view with `shake` 0 does not wobble.
    EXPECT_LT(angle_between(col(at_tick(0, 128), 1), col(calm.eye().facing, 1)),
              angle_between(col(at_tick(0, 256), 1), col(calm.eye().facing, 1)));
    view.shake = 0;
    cinematic_camera still;
    still.reset(view, 0);
    still.step(s);
    EXPECT_EQ(still.eye().facing, calm.eye().facing);
}

// ---- determinism and the edges of the world ---------------------------------------------------

namespace {

/// The views of every motion and framing, for the runs below.
std::vector<cinematic_view> all_views() {
    std::vector<cinematic_view> views;
    views.push_back(make_view({300, -900, 200}, {0, 50, 0}));
    views.push_back(orbit_view({700, -300, 100}, 30, cinematic_orbit_axis::up));
    views.push_back(orbit_view({700, -300, 100}, -45, cinematic_orbit_axis::ahead));
    views.push_back(drift_view({0, -800, 0}, {900, -100, 300}, 3, cinematic_drift_end::loop));
    views.push_back(drift_view({0, -800, 0}, {900, -100, 300}, 3, cinematic_drift_end::back));
    views.push_back(chase_view(50, 30));
    views.push_back(chase_view(200, 90));
    views.push_back(flyby_view(1500, 200, 50, 2500));
    auto framed = chase_view(20, 20);
    framed.frame = cinematic_frame::ship_and_target;
    views.push_back(framed);
    auto shaky = make_view({0, -1000, 0});
    shaky.shake = 200;
    views.push_back(shaky);
    for (auto& v : views)
        v.avoid_hulls = true;
    return views;
}

/// The eyes of a view over a scripted flight of 500 ticks: a ship that turns and speeds up, a
/// target that circles it, a blow now and then, and a hull.
std::vector<wide::free_eye> run(const cinematic_view& view, int stride, int rate) {
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, ship_at, true));
    cinematic_camera camera;
    camera.reset(view, 40, rate);
    std::vector<wide::free_eye> out;
    for (int tick = 40; tick < 540; tick += stride) {
        const int k = tick - 40;
        const auto at = plus_units(ship_at, 3 * k, 5 * k - k * k / 100, k / 3);
        const auto facing = wide::from_angles(static_cast<std::uint32_t>(k) * 0x00400000u,
                                              static_cast<std::uint32_t>(k % 50) * 0x00100000u,
                                              static_cast<std::uint32_t>(k % 70) * 0x00200000u);
        bodies[0].at = at;
        bodies[0].facing = facing;
        const auto hulls = hulls_of(bodies);
        auto s = snap(tick, at, facing);
        s.hulls = hulls;
        s.target = plus_units(at, (k % 40) * 100 - 2000, 3000 - (k % 30) * 150, 500);
        s.blow = k % 90 < 10 ? 200 : 0;
        camera.step(s);
        out.push_back(camera.eye());
    }
    return out;
}

} // namespace

TEST(CinematicCamera, TwoRunsGiveTheSameEyes) {
    for (const auto& view : all_views()) {
        const auto a = run(view, 1, 70), b = run(view, 1, 70);
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t i = 0; i < a.size(); ++i)
            ASSERT_EQ(a[i], b[i]) << view.id << " " << i;
    }
}

TEST(CinematicCamera, ResetStartsTheViewAgain) {
    for (const auto& view : all_views()) {
        cinematic_camera camera;
        camera.reset(view, 40, 70);
        camera.step(snap(40));
        const auto first = camera.eye();
        for (int tick = 41; tick < 200; ++tick)
            camera.step(snap(tick, plus_units(ship_at, tick, 0, 0)));
        camera.reset(view, 40, 70);
        camera.step(snap(40));
        EXPECT_EQ(camera.eye(), first) << view.id;
    }
}

TEST(CinematicCamera, TimedMotionsDoNotDependOnWhichTicksAreStepped) {
    // The eye of fixed, orbit and drift at a tick is a function of the ship at that tick and the
    // tick: skipping ticks does not move it.
    const auto views = all_views();
    for (const std::size_t i :
         {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{3}, std::size_t{4}}) {
        const auto every = run(views[i], 1, 70), sparse = run(views[i], 7, 70);
        for (std::size_t j = 0; j < sparse.size(); ++j)
            EXPECT_EQ(sparse[j], every[j * 7]) << i << " " << j;
    }
}

TEST(CinematicCamera, TheTickRateScalesTheMotionsInTime) {
    // A drift of 2 seconds is half done after 1 second at any tick rate.
    for (const int rate : {1, 10, 35, 70, 144}) {
        cinematic_camera camera;
        camera.reset(drift_view({0, 0, 0}, {1000, 0, 0}, 2, cinematic_drift_end::hold), 0, rate);
        camera.step(snap(rate));
        EXPECT_EQ(camera.eye().at.x - ship_at.x, 500 * 256) << rate;
        camera.step(snap(2 * rate));
        EXPECT_EQ(camera.eye().at.x - ship_at.x, 1000 * 256) << rate;
    }
}

namespace {

void expect_sound(const wide::free_eye& e, const std::string& what) {
    EXPECT_LE(std::abs(std::int64_t{e.at.x}), reach) << what;
    EXPECT_LE(std::abs(std::int64_t{e.at.y}), reach) << what;
    EXPECT_LE(std::abs(std::int64_t{e.at.z}), reach) << what;
    // The attitude is still a rotation: unit columns (to a few parts in a million), at right
    // angles to each other.
    for (int c = 0; c < 3; ++c) {
        EXPECT_NEAR(dot(col(e.facing, c), col(e.facing, c)), 1.0, 1e-4) << what << " column " << c;
        EXPECT_NEAR(dot(col(e.facing, c), col(e.facing, (c + 1) % 3)), 0.0, 1e-4)
            << what << " columns " << c << " and " << (c + 1) % 3;
    }
}

} // namespace

TEST(CinematicCamera, EdgesOfTheWorldDoNotOverflow) {
    const auto edge = static_cast<std::int32_t>(reach);
    const std::array<wide::vec, 4> places{
        {{edge, edge, edge}, {-edge, -edge, -edge}, {edge, -edge, 0}, {0, 0, 0}}};
    const std::array<wide::mat, 3> attitudes{
        wide::identity(), heading_east(), wide::from_angles(0x30000000u, 0x0c000000u, 0x50000000u)};
    auto far_views = all_views();
    far_views.push_back(make_view({32767, -32767, 32767}, {-32767, 32767, -32767}));
    far_views.push_back(drift_view({-32767, 32767, -32767}, {32767, -32767, 32767}, 120,
                                   cinematic_drift_end::loop));
    far_views.push_back(orbit_view({32767, 32767, 32767}, 180, cinematic_orbit_axis::up));
    far_views.push_back(flyby_view(32767, 32767, 32767, 60000));
    for (auto& v : far_views) {
        v.avoid_hulls = true;
        v.frame = cinematic_frame::ship_and_target;
    }
    // A huge hull: a sphere of the largest radius, and a box a station's size.
    std::vector<body_case> bodies;
    bodies.push_back(make_body({box(-100, -100, -100, 200, 200, 200)}, wide::vec{}, true));
    bodies.push_back(
        make_body({}, wide::vec{}, false, false, std::numeric_limits<std::int32_t>::max()));
    bodies.push_back(
        make_body({box(-32000, -32000, -32000, 32000, 32000, 32000)}, wide::vec{}, false));
    for (const auto& view : far_views) {
        for (const auto& at : places) {
            for (const auto& facing : attitudes) {
                for (const bool with_hulls : {false, true}) {
                    cinematic_camera camera;
                    camera.reset(view, 0, 70);
                    const wide::vec target{-at.x, -at.y, -at.z};
                    for (const int tick : {0, 1, 70, 5000, 1000000, 2000000000}) {
                        auto hull_bodies = bodies;
                        for (auto& b : hull_bodies)
                            b.at = at, b.facing = facing;
                        const auto hulls = hulls_of(hull_bodies);
                        auto s = snap(tick, at, facing);
                        s.target = target;
                        s.blow = 256;
                        if (with_hulls)
                            s.hulls = hulls;
                        camera.step(s);
                        expect_sound(camera.eye(), view.id);
                    }
                }
            }
        }
    }
}

TEST(CinematicCamera, ALongRunOfTicksKeepsTheOrbitExact) {
    // Two thousand million ticks in: the angle is worked out whole, not added up, so a full turn
    // still lands on the start. 180 degrees a second at 1 tick a second: a turn every 2 ticks.
    cinematic_camera camera;
    camera.reset(orbit_view({0, -1000, 0}, 180, cinematic_orbit_axis::up), 0, 1);
    camera.step(snap(0));
    const auto start = camera.eye().at;
    camera.step(snap(2'000'000'000));
    EXPECT_EQ(camera.eye().at, start);
    camera.step(snap(2'000'000'001));
    EXPECT_EQ(camera.eye().at, plus_units(ship_at, 0, 1000, 0));
}
