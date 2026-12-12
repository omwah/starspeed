// The camera of a cinematic view (games/common/screens/cinematic_camera.h): where the free eye is
// and which way it looks at each tick, for each motion. The expected numbers are worked out here
// from the formulas of each motion, written out on their own (by hand, or in the test's own
// arithmetic with simple axes), and not taken from what the camera gives.
#include "games/common/screens/cinematic_camera.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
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

TEST(CinematicCamera, ChaseKeepsTheShipsOffsetWhileItMoves) {
    // A ship flying steadily east: the camera trails it by a steady gap along its path and never
    // gets ahead of it.
    cinematic_camera camera;
    camera.reset(chase_view(50, 30), 0, 70);
    wide::vec at = ship_at;
    std::int64_t last_gap = 0;
    for (int tick = 0; tick < 300; ++tick) {
        at.x += 100 * 256;
        camera.step(snap(tick, at, heading_east()));
        // The camera is 1000 units behind the ship's centre along the path (-x), which is the
        // lagged ship's place less 1000 units; so it is 1000 units behind where the ship was.
        const std::int64_t gap = at.x - 1000 * 256 - camera.eye().at.x;
        EXPECT_GE(gap, 0) << tick;
        last_gap = gap;
    }
    EXPECT_GT(last_gap, 0);
    EXPECT_LT(last_gap, 100 * 256 * 14);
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
/// bodies about, and the view's `avoid_hulls` as given.
wide::vec eye_with(const std::vector<body_case>& bodies, cinematic_point at, bool avoid = true) {
    auto view = make_view(at);
    view.avoid_hulls = avoid;
    cinematic_camera camera;
    camera.reset(view, 0);
    const auto hulls = hulls_of(bodies);
    auto s = snap(0);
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
    // clearance of 4 units.
    EXPECT_LE(eye.x, ship_at.x + 1796 * 256);
    EXPECT_GE(eye.x, ship_at.x + 1795 * 256);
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
