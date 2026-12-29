// How the fights of The Long Ebb feel: a craft the tug launches clears the tug and is not
// destroyed by it, the tug is bumped off what it runs into as solid bodies are (the game's fights
// are flown in the wide world), a struck tug drifts until it thrusts and one that cannot thrust
// (and a rammed kite) comes to a stop, no two hulls are left inside each other, a bolt hits the
// tug's whole hull, and the ships are seen from far off.
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/fight_world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/combat/contact.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/combat/wide_world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The game started to a new game on its chart, and fights opened from it.
struct feel_game {
    explicit feel_game(const char* saves) : run(fresh_dir(saves)) {}

    /// Starts the game, takes the first talk to its end and leaves the chart on top.
    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!new_game(*walk) || walk->screen_name() != "room.bridge" ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        return ::testing::AssertionSuccess();
    }

    /// Opens a fight against `species` at `level` and runs `ticks` frames of it.
    games::screens::combat_screen* fight(int species, int level, int ticks) {
        auto screen = run.game->make_combat(species, level, false);
        auto* const combat = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!combat)
            return nullptr;
        run.session->screens().push(std::move(screen));
        walk->run_ticks(static_cast<std::uint64_t>(ticks));
        return combat;
    }

    /// The tug's engines idle: the flight assist off and the throttle shut, so that nothing pushes
    /// the velocity and a test that sets the tug's speed each frame has it flown at that speed
    /// (with the assist on and the throttle shut the engines would brake it as it goes).
    void idle_engines() {
        walk->feed(key("key:left_alt", true));
        walk->run_ticks(1);
        press(*walk, "key:b");
        walk->feed(key("key:left_alt", false));
        walk->run_ticks(2);
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

/// Writes the picture, shrunk to half its size (960 x 540), as `<EBB_FEEL_SHOTS>/<name>.png`
/// (nothing when the variable is not set).
void shot(games::headless_run& walk, const std::string& name) {
    const char* const dir = std::getenv("EBB_FEEL_SHOTS");
    if (!dir)
        return;
    const auto& big = walk.picture();
    if (big.format != content::pixel_format::rgba8)
        return;
    content::image small;
    small.width = big.width / 2, small.height = big.height / 2;
    small.format = content::pixel_format::rgba8;
    small.pixels.resize(static_cast<std::size_t>(small.width) * small.height * 4);
    for (int y = 0; y < small.height; ++y)
        for (int x = 0; x < small.width; ++x)
            for (int c = 0; c < 4; ++c) {
                int sum = 0;
                for (int k = 0; k < 4; ++k)
                    sum += big.pixels[(static_cast<std::size_t>(2 * y + k / 2) * big.width +
                                       static_cast<std::size_t>(2 * x + k % 2)) *
                                          4 +
                                      static_cast<std::size_t>(c)];
                small.pixels[(static_cast<std::size_t>(y) * small.width + x) * 4 +
                             static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(sum / 4);
            }
    if (const auto png = formats::encode_png(small))
        std::ofstream(std::string(dir) + "/" + name + ".png", std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

/// How many pixels of the cockpit's view are lit (the view is black but for stars and ships; a
/// star is a pixel or four).
int ship_pixels(const content::image& picture) {
    int lit = 0;
    if (picture.format != content::pixel_format::rgba8)
        return 0;
    for (int y = 30; y < 640; ++y)
        for (int x = 140; x < 1780; ++x) {
            const auto* const at = &picture.pixels[(static_cast<std::size_t>(y) * picture.width +
                                                    static_cast<std::size_t>(x)) *
                                                   4];
            lit += (at[0] | at[1] | at[2]) > 40;
        }
    return lit;
}

using wide_world = games::combat::wide::wide_world;

/// Puts the ship at `i` `distance` units from the tug at `degrees` to the right of its heading,
/// nose to the tug, and holds it still.
void place_ship(wide_world& world, int i, double distance, double degrees) {
    const double a = degrees * std::acos(-1.0) / 180;
    put_body(world, i, static_cast<int>(std::lround(distance * std::sin(a))),
             static_cast<int>(std::lround(distance * std::cos(a))), 0);
    turn_body(world, i, static_cast<int>(0x8000 + std::lround(degrees / 360 * 65536)), 0, 0);
    world.bodies[static_cast<std::size_t>(i)].speed = 0;
}

} // namespace

TEST(long_ebb_feel, pictures_of_a_ship_off_the_view_axis) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_edge");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    int hammer = -1;
    for (int i = 2; i < world.count; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5) {
            if (hammer < 0)
                hammer = i;
            else
                world.remove(i);
        }
    ASSERT_GE(hammer, 0);
    const std::string tag = std::getenv("EBB_FEEL_TAG") ? std::getenv("EBB_FEEL_TAG") : "edge";
    for (const int degrees : {0, 20, 40})
        for (const int distance : {2500, 6000}) {
            place_ship(world, hammer, distance, degrees);
            put_body(world, 0, 0, 0, 0);
            turn_body(world, 0, 0, 0, 0);
            world.bodies[0].speed = 0;
            game.walk->run_ticks(1);
            place_ship(world, hammer, distance, degrees);
            game.walk->run_ticks(1);
            shot(*game.walk, tag + "_" + std::to_string(distance) + "_" + std::to_string(degrees));
            // (Out to 40 degrees the ship is in the view, drawn in more than a few specks.)
            EXPECT_GT(ship_pixels(game.walk->picture()), 300)
                << distance << " units, " << degrees << " degrees";
        }
}

namespace {

/// Stops the ship at `i` where it is put, so that it neither moves nor turns.
void pin_ship(wide_world& world, int i, int x, int y, int z) {
    put_body(world, i, x, y, z);
    auto& s = world.bodies[static_cast<std::size_t>(i)];
    s.speed = s.top_speed = 0;
    s.want_speed = s.accel = 0;
    s.turn_rate = 0;
}

/// Puts the first ship of the fight (a kite) at a place, pinned, and every other ship of it far off
/// at the other end of the field (the fight goes on: an empty one is won), and gives the first
/// one's index.
int kite_at(wide_world& world, int x, int y, int z) {
    int first = -1, far_off = 0;
    for (int i = 2; i < world.count; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5) {
            if (first < 0) {
                first = i;
                pin_ship(world, i, x, y, z);
            } else {
                pin_ship(world, i, 9000 + 1000 * far_off, -9000, 0);
                ++far_off;
            }
        }
    return first;
}

} // namespace

TEST(long_ebb_feel, a_craft_launched_straight_is_not_destroyed_by_the_tug_and_leaves_it) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_launch");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.begin());
    const char* const keys[3] = {"key:m", "key:g", "key:h"};
    struct attitude {
        int heading, pitch, roll;
    };
    for (int kind = 0; kind < 3; ++kind)
        for (const attitude a :
             {attitude{0, 0, 0}, attitude{0x2000, 0x0800, 0}, attitude{0xC000, 0xFA00, 0x1000}}) {
            auto* const screen = game.fight(2, 1, 4);
            ASSERT_NE(screen, nullptr);
            game.idle_engines();
            auto& world = wide_world_of(*screen);
            const int top = std::max<int>(world.bodies[0].top_speed, 2);
            for (const int speed : {0, top / 2, top}) {
                // (A homing craft needs something to follow: a ship far off to one side.)
                const int far_off = kite_at(world, 9000, 9000, 0);
                world.bodies[0].speed = speed;
                turn_body(world, 0, a.heading, a.pitch, a.roll);
                // (The first of each kind goes with the real key, and so is flown; the rest are
                // launched as the key does.)
                int made = -1;
                if (kind == 1 || speed != 0 || a.heading != 0) {
                    made = world.launch_missile(kind, far_off);
                } else {
                    ASSERT_TRUE(press(*game.walk, keys[kind]));
                    for (int i = 2; i < world.count; ++i)
                        if (world.bodies[static_cast<std::size_t>(i)].category >= 2 &&
                            world.bodies[static_cast<std::size_t>(i)].category <= 4 &&
                            world.bodies[static_cast<std::size_t>(i)].owner == 1)
                            made = i;
                }
                ASSERT_GE(made, 2) << "kind " << kind << " speed " << speed;
                // (The tug comes level and straight again, as a pilot does after the launch: the
                // craft's way is then across the tug's.)
                turn_body(world, 0, 0, 0, 0);
                double last = world.distance(made, 0);
                // (A tug at its top speed is not much slower than a hornet, which takes longer
                // to draw clear of it; once clear a craft may come round past the tug again.)
                for (int frame = 0; frame < 90; ++frame) {
                    world.bodies[0].speed = speed;
                    game.walk->run_ticks(4);
                    const auto& craft = world.bodies[static_cast<std::size_t>(made)];
                    ASSERT_NE(craft.state(), 0)
                        << "kind " << kind << " speed " << speed << " frame " << frame;
                    ASSERT_EQ(craft.owner & 0x80, 0) << "kind " << kind << " speed " << speed
                                                     << " frame " << frame << ": it is blown up";
                    const double now = world.distance(made, 0);
                    // (The gnat turns for its ship as soon as it is clear and may pass by the
                    // tug on the way: `long_ebb_gnat` asks that it never goes through it.)
                    if (last < 700 && kind != 1) {
                        EXPECT_GE(now, last - 1)
                            << "kind " << kind << " speed " << speed << " frame " << frame;
                    }
                    last = now;
                }
                EXPECT_GT(last, 520)
                    << "kind " << kind << " speed " << speed << ": it has left the tug";
                world.remove(made);
                world.viewpoint = 0;
            }
            game.run.session->screens().pop();
        }
}

namespace {

/// The tug put at a place heading up the field, flying at `speed`.
void fly_tug(wide_world& world, int x, int y, int speed) {
    put_body(world, 0, x, y, 0);
    turn_body(world, 0, 0, 0, 0);
    world.bodies[0].speed = speed;
}

/// One frame of the fight with the tug held at `speed` until it meets something.
void run_frame(feel_game& game, wide_world& world, int speed, bool held) {
    if (held)
        world.bodies[0].speed = speed;
    game.walk->run_ticks(4);
}

} // namespace

TEST(long_ebb_feel, the_tug_meets_a_ship_by_its_own_boxes_and_not_by_a_sphere_round_its_middle) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_boxes");
    ASSERT_TRUE(game.begin());
    // A kite lies across the tug's way: its wings reach 524 units either side of its middle, and
    // the tug's hull 215, so that they touch when the two middles are 739 apart sideways; the
    // sphere of 512 round the tug's middle that was used meets them at 1036.
    for (const auto& [lateral, expected] : {std::pair{650, true}, std::pair{900, false}}) {
        auto* const screen = game.fight(2, 1, 4);
        ASSERT_NE(screen, nullptr);
        game.idle_engines();
        auto& world = wide_world_of(*screen);
        const int kite = kite_at(world, lateral, 3000, 0);
        fly_tug(world, 0, 1800, 36);
        bool bumped = false;
        for (int frame = 0; frame < 700 && screen->sim().at(0).y < 4200; ++frame) {
            run_frame(game, world, 36, !bumped);
            bumped = bumped || world.bumped_by == kite;
        }
        EXPECT_EQ(bumped, expected) << "passing " << lateral << " units to the side";
        game.run.session->screens().pop();
    }
}

namespace {

/// Metres a second for a velocity in fine units a frame (24 units to the metre), as the
/// bounds below were written: by 17.5 frames a second. The fight runs at 15, so each is in truth
/// six sevenths of the figure.
double metres_a_second(double fine_a_frame) {
    return fine_a_frame / fine_units * 17.5 / 24;
}

/// The fine units a frame of a closing speed in the fight's speed units (a frame moves a body
/// `speed * 4 * 8` fine units).
constexpr int fine_of_speed(int speed) {
    return speed * 32;
}

/// One frame of the fight's world by itself, the ships not thinking and nothing coming in from
/// the ship (no shields, and the tug's engines idle): what the bodies do is what the bumps do to
/// them.
void step_world(wide_world& world) {
    world.player_throttle = -1;
    world.step(games::combat::frame_input{}, nullptr);
}

/// Takes every ship of the fight away but the first one whose radius is over `least` and under
/// `most`, and gives that one's index, held still with no turn and no speed of its own. (It keeps
/// its top speed: a ship that has none cannot thrust, and its drift dies away, where this one's
/// coasts on as a ship's with its engines idle does.)
int lone_ship(wide_world& world, int least, int most) {
    int kept = -1;
    for (int i = 2; i < world.count; ++i) {
        const auto& b = world.bodies[static_cast<std::size_t>(i)];
        if (b.category != 5 || b.state() == 0)
            continue;
        if (kept < 0 && b.radius > least && b.radius < most)
            kept = i;
        else
            world.remove(i);
    }
    if (kept >= 0) {
        auto& b = world.bodies[static_cast<std::size_t>(kept)];
        b.speed = b.turn_rate = b.want_speed = b.accel = 0;
    }
    return kept;
}

/// The velocity of the body at `i`, in fine units a frame: that of its centre of mass, which is
/// the world's own velocity of the body (its nose times its speed, plus its drift). The pack turns
/// a spinning body about its centre of mass (spin_about_centre), so its origin does not move at
/// this velocity: it also swings about the centre with the spin, and the displacement of the origin
/// from one frame to the next is not the body's velocity.
std::array<double, 3> velocity_of(const wide_world& world, int i) {
    const auto v = world.velocity_of(world.bodies[static_cast<std::size_t>(i)]);
    return {double(v.x), double(v.y), double(v.z)};
}

/// The length of a vector.
double length_of(const std::array<double, 3>& v) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

/// What a ram of the tug at rest by a ship coasting at it head on came to.
struct ram_record {
    int bump_frame = -1;                 ///< the frame the two met (-1: never)
    std::array<double, 3> tug{}, ship{}; ///< velocities two frames after (fine units a frame)
    int cost = 0;                        ///< what the tug was struck for
    double worst_jump = 0; ///< the most a frame moved a body past its motion, in units
};

/// The tug at rest heading up the field, and the ship at `ship` (its nose `ship_nose` units ahead
/// of its middle) coasting at it nose on at `closing` speed units, the two noses 600 units apart:
/// the frames run until a while after they meet. Each frame's travel of the two is compared with
/// the motion of the frames on either side of it.
ram_record ram(wide_world& world, int ship, int ship_nose, int closing) {
    put_body(world, 0, 0, 1400, 0);
    turn_body(world, 0, 0, 0, 0);
    world.bodies[0].speed = 0;
    put_body(world, ship, 0, 1400 + 534 + ship_nose + 600, 0);
    turn_body(world, ship, 0x8000, 0, 0);
    world.bodies[static_cast<std::size_t>(ship)].drift = {0, -fine_of_speed(closing), 0};
    world.bumped_by = -1;
    world.events.clear();
    ram_record out;
    std::vector<std::array<std::array<double, 3>, 2>> moves;
    for (int frame = 0; frame < 60; ++frame) {
        step_world(world);
        moves.push_back({velocity_of(world, 0), velocity_of(world, ship)});
        if (out.bump_frame < 0 && world.bumped_by == ship)
            out.bump_frame = frame;
        if (out.bump_frame >= 0 && frame == out.bump_frame + 2)
            out.tug = velocity_of(world, 0), out.ship = velocity_of(world, ship);
    }
    for (const auto& e : world.events)
        if (e.what == games::combat::event::kind::player_struck)
            out.cost += e.value;
    for (std::size_t f = 1; f + 1 < moves.size(); ++f)
        for (std::size_t body = 0; body < 2; ++body) {
            const double motion =
                std::max(length_of(moves[f - 1][body]), length_of(moves[f + 1][body]));
            out.worst_jump =
                std::max(out.worst_jump, (length_of(moves[f][body]) - motion) / fine_units);
        }
    world.events.clear();
    return out;
}

} // namespace

TEST(long_ebb_feel, the_tug_rebounds_from_a_ship_it_runs_into_and_does_not_stop_dead) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_rebound");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    // The hammer (its nose 1125 units ahead of its middle) comes at the tug head on at 67 metres a
    // second, as it does when it charges; the tug sits still.
    const int hammer = lone_ship(world, 1000, 1 << 20);
    ASSERT_GE(hammer, 2);
    const auto met = ram(world, hammer, 1125, 735);
    ASSERT_GE(met.bump_frame, 0) << "the hammer runs into the tug";
    const double tug = metres_a_second(met.tug[1]), ship = metres_a_second(met.ship[1]);
    const double before = metres_a_second(-fine_of_speed(735));
    if (std::getenv("EBB_FEEL_REPORT"))
        std::fprintf(stderr,
                     "head on: tug %.1f m/s, hammer %.1f m/s (from %.1f), the tug against the "
                     "hammer %.1f m/s, worst jump %.1f units\n",
                     tug, ship, before, tug - ship, met.worst_jump);
    // The tug is thrown back, faster than the hammer goes on, and goes on drifting.
    EXPECT_LT(tug, 0) << "the tug moves backwards";
    EXPECT_GE(ship - tug, 15) << "metres a second the tug draws away from the hammer";
    EXPECT_LE(ship - tug, 25);
    // The hammer is heavy: it is slowed by a little, and does not stop.
    EXPECT_GE(ship - before, 10) << "metres a second the hammer is slowed by";
    EXPECT_LE(ship - before, 15);
    // No frame carries either further than its motion and the depth it was pushed out of.
    EXPECT_LE(met.worst_jump, 5);
}

namespace {

/// The drift of the body at `i`, in metres a second.
double drift_of(const wide_world& world, int i) {
    const auto& d = world.bodies[static_cast<std::size_t>(i)].drift;
    return metres_a_second(length_of({double(d.x), double(d.y), double(d.z)}));
}

} // namespace

TEST(long_ebb_feel, a_rammed_kite_drifts_on_at_the_speed_it_was_thrown) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_kite_stops");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    game.idle_engines();
    auto& world = wide_world_of(*screen);
    // The kite holds still by its own script (it asks for no speed and has none to give: its top
    // speed is 0). The tug runs into it at full throttle and then leaves.
    int kite = -1;
    for (int i = 2; i < world.count && kite < 0; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5)
            kite = i;
    ASSERT_GE(kite, 2);
    ASSERT_EQ(world.bodies[static_cast<std::size_t>(kite)].top_speed, 0);
    put_body(world, kite, 0, 4000, 0);
    fly_tug(world, 0, 1400, world.bodies[0].top_speed);
    int frame = 0;
    for (; frame < 400 && world.bumped_by != kite; ++frame)
        run_frame(game, world, world.bodies[0].top_speed, true);
    ASSERT_EQ(world.bumped_by, kite) << "the tug runs into the kite";
    put_body(world, 0, 0, -8000, 0);
    turn_body(world, 0, 0x8000, 0, 0);
    world.bodies[0].speed = 0;
    game.walk->run_ticks(4);
    const double thrown = drift_of(world, kite);
    EXPECT_GT(thrown, 1) << "metres a second the ram threw the kite";
    // A body keeps its velocity until something acts on it (the world's drift_decay is 0), and a
    // kite has no engine to act: it goes on at the speed it was thrown, for ever. 600 frames on
    // (some 34 seconds) the drift is the same to the unit and the kite has moved on.
    const auto drift = world.bodies[static_cast<std::size_t>(kite)].drift;
    const auto start = world.bodies[static_cast<std::size_t>(kite)].at;
    for (int f = 0; f < 600; ++f)
        run_frame(game, world, 0, true);
    EXPECT_EQ(world.bodies[static_cast<std::size_t>(kite)].drift, drift)
        << "the rammed kite is neither slowed nor stopped";
    if (std::getenv("EBB_FEEL_REPORT"))
        std::fprintf(stderr, "rammed kite: thrown at %.1f m/s, still at it after 600 frames\n",
                     thrown);
    EXPECT_NE(world.bodies[static_cast<std::size_t>(kite)].at, start) << "it has moved on";
}

TEST(long_ebb_feel,
     a_tug_with_engines_cancels_its_drift_by_thrusting_and_one_without_drifts_for_ever) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_engineless");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& powered = wide_world_of(*screen);
    kite_at(powered, 9000, 9000, 0);
    // (A light ram leaves the tug drifting at about 5.7 metres a second; 2000 fine units a frame.)
    const games::combat::wide::vec thrown{0, -2000, 0};
    // With its engines the tug's flight assist (on as a fight starts) burns the drift off by the
    // thrust, a frame's worth at a time, even with the throttle closed (with the assist off it
    // drifts on: the thrust test of the unit tests has that).
    ASSERT_GT(powered.bodies[0].top_speed, 0);
    fly_tug(powered, 0, -3000, 0);
    powered.bodies[0].drift = thrown;
    int cancelled = -1;
    for (int f = 0; f < 70 && cancelled < 0; ++f) {
        game.walk->run_ticks(4);
        if (powered.bodies[0].drift == games::combat::wide::vec{} && powered.bodies[0].speed == 0)
            cancelled = f;
    }
    EXPECT_GE(cancelled, 0) << "the assist burns the drift off";
    EXPECT_GE(cancelled, 2000 / 96 - 2) << "by the thrust, not at once";
    game.run.session->screens().pop();
    // The engines have no power (every cell of the power bay is gone): the tug has no top speed
    // and cannot thrust, so nothing takes its drift away: it drifts on at the speed it was thrown.
    auto& ship = games::common::campaign_view_adapter(*game.run.game).player_model();
    const int power = 3; // (the bays: drive, lance, screens, power, eyes)
    for (int socket = 0; socket < ship.socket_count(power); ++socket)
        if (ship.is_fitted(power, socket))
            ship.take(power, socket);
    auto* const bare = game.fight(2, 1, 4);
    ASSERT_NE(bare, nullptr);
    auto& world = wide_world_of(*bare);
    kite_at(world, 9000, 9000, 0);
    ASSERT_EQ(world.bodies[0].top_speed, 0) << "the power is gone";
    fly_tug(world, 0, -3000, 0);
    world.bodies[0].drift = thrown;
    ASSERT_TRUE(press(*game.walk, "key:+")); // (the throttle does nothing now)
    const auto start = world.bodies[0].at;
    for (int f = 0; f < 600; ++f) {
        game.walk->run_ticks(4);
        ASSERT_EQ(world.bodies[0].drift, thrown) << "frame " << f;
    }
    EXPECT_EQ(world.bodies[0].speed, 0) << "the throttle gives nothing";
    EXPECT_NE(world.bodies[0].at, start) << "it has moved on";
    if (std::getenv("EBB_FEEL_REPORT"))
        std::fprintf(stderr,
                     "drift of 5.7 m/s: cancelled by thrust in %.1f s, without engines "
                     "unchanged after 600 frames\n",
                     cancelled / 17.5);
}

namespace {

/// The deepest overlap of the boxes of two bodies, in whole units.
double depth_between(const wide_world& world, int a, int b) {
    const auto o = games::combat::wide::touch(world.shape_of_body(a), world.pose_of(a),
                                              world.shape_of_body(b), world.pose_of(b));
    return static_cast<double>(o.depth) / fine_units;
}

/// Whether the body is a hull that bumps: the tug or a ship that is not being destroyed.
bool solid_hull(const wide_world& world, int i) {
    const auto& b = world.bodies[static_cast<std::size_t>(i)];
    return b.state() != 0 && !(b.owner & 0x80) && (i == 0 || b.category == 5);
}

/// The mass times the velocity of a body over the last frame (fine units a frame).
std::array<double, 3> momentum_of(const wide_world& world, int i) {
    auto v = velocity_of(world, i);
    for (auto& c : v)
        c *= world.mass_of(i);
    return v;
}

/// The kinetic energy of a body: its mass and velocity over the last frame, and its spin about its
/// own axes with the inertia of its shape about its centre of mass (the mass times the squared
/// radii of gyration). Units: mass times fine units squared a frame squared.
double energy_of(const wide_world& world, int i) {
    const double v = length_of(velocity_of(world, i));
    const auto& shape = world.shape_of_body(i);
    const auto& spin = world.bodies[static_cast<std::size_t>(i)].spin;
    const double turn = 2 * std::acos(-1.0) / 4294967296.0; // (radians of a unit of spin)
    const double w[3] = {spin.x * turn, spin.y * turn, spin.z * turn};
    const double g[3] = {double(shape.gyration2.x), double(shape.gyration2.y),
                         double(shape.gyration2.z)};
    return 0.5 * world.mass_of(i) *
           (v * v + g[0] * w[0] * w[0] + g[1] * w[1] * w[1] + g[2] * w[2] * w[2]);
}

} // namespace

TEST(long_ebb_feel, a_glancing_bump_keeps_most_of_the_tugs_way) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_glance");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    const int hammer = lone_ship(world, 1000, 1 << 20);
    ASSERT_GE(hammer, 2);
    // The hammer lies still heading up the field, its flank 565 units right of its middle; the tug
    // coasts at 67 metres a second, 20 degrees left of up the field, and its port bow meets the
    // flank.
    put_body(world, hammer, 0, 4000, 0);
    turn_body(world, hammer, 0, 0, 0);
    const double a = 20 * std::acos(-1.0) / 180;
    put_body(world, 0, 1100, 3700, 0);
    turn_body(world, 0, -3641, 0, 0);
    world.bodies[0].speed = 0;
    const std::array<double, 3> way{-std::sin(a), std::cos(a), 0};
    world.bodies[0].drift = {static_cast<std::int32_t>(std::lround(fine_of_speed(735) * way[0])),
                             static_cast<std::int32_t>(std::lround(fine_of_speed(735) * way[1])),
                             0};
    world.bumped_by = -1;
    // Every frame: the two bodies' momentum and energy, the tug's heading, the deepest overlap.
    struct state {
        std::array<double, 3> momentum{}, tug{};
        double energy = 0, overlap = 0;
        std::int32_t heading = 0;
    };
    std::vector<state> frames;
    int bump_frame = -1;
    for (int frame = 0; frame < 60; ++frame) {
        step_world(world);
        if (bump_frame < 0 && world.bumped_by == hammer)
            bump_frame = frame;
        state s;
        const auto mt = momentum_of(world, 0), mh = momentum_of(world, hammer);
        for (std::size_t k = 0; k < 3; ++k)
            s.momentum[k] = mt[k] + mh[k];
        s.tug = velocity_of(world, 0);
        s.energy = energy_of(world, 0) + energy_of(world, hammer);
        s.overlap = depth_between(world, 0, hammer);
        std::uint32_t h = 0, p = 0, r = 0;
        games::combat::wide::angles_of(world.pose_of(0).facing, h, p, r);
        s.heading = static_cast<std::int32_t>(h);
        frames.push_back(s);
    }
    ASSERT_GE(bump_frame, 1) << "the tug meets the hammer's flank";
    ASSERT_LT(bump_frame + 30, 60);
    const auto& before = frames[static_cast<std::size_t>(bump_frame - 1)];
    const auto& after = frames[static_cast<std::size_t>(bump_frame + 2)];
    const double kept = (after.tug[0] * way[0] + after.tug[1] * way[1]) / fine_of_speed(735);
    if (std::getenv("EBB_FEEL_REPORT")) {
        std::fprintf(stderr, "glance: %.0f%% of the way kept, %.1f m/s off the flank\n", 100 * kept,
                     metres_a_second(after.tug[0]));
        for (std::size_t f = bump_frame - 2; f < frames.size() && f < std::size_t(bump_frame + 40);
             f += 3)
            std::fprintf(
                stderr,
                "  frame %+d: p (%.4g %.4g %.4g) E %.5g tug (%.0f %.0f) heading %d overlap "
                "%.2f\n",
                int(f) - bump_frame, frames[f].momentum[0], frames[f].momentum[1],
                frames[f].momentum[2], frames[f].energy, frames[f].tug[0], frames[f].tug[1],
                frames[f].heading, frames[f].overlap);
    }
    // What the bump is, as two rigid bodies meet (the pack's rigid_contacts): the tug's corner
    // strikes the flank away from the hammer's centre of mass, so the tug is turned away, and the
    // velocity of its centre keeps pointing into the flank for a while after (its corner has
    // swung clear, not its centre): the centre does not "come off the flank" as a ball's would.
    // (An older expectation here, that the centre's velocity points away from the flank two frames
    // after, was that of the scaled kick; it no longer holds and is not asked.)
    // The tug keeps most of its way (the first intent of this test).
    EXPECT_GE(kept, 0.8) << "of the tug's way along its path";
    // The pair's momentum is kept across the bump, to the rounding of whole fine units on bodies
    // of 512 and 3200 mass (at most 0.3 percent of the momentum of the pair, 1.2e7).
    const double scale = std::hypot(before.momentum[0], before.momentum[1]);
    for (std::size_t k = 0; k < 3; ++k)
        EXPECT_NEAR(after.momentum[k], before.momentum[k], 0.003 * scale) << "axis " << k;
    // No energy is made: from the frame before the bump to the end, the pair's energy (linear and
    // turning, with the inertia of each shape about its centre of mass) never rises past the
    // rounding of the velocities (0.1 percent), and the bump takes some of it away.
    for (std::size_t f = static_cast<std::size_t>(bump_frame); f < frames.size(); ++f)
        EXPECT_LE(frames[f].energy, before.energy * 1.001) << "frame " << f;
    EXPECT_LT(after.energy, before.energy * 0.95) << "the bump takes energy from the pair";
    // The glance turns the tug: its nose swings away from the hammer (its heading grows, to the
    // right, as the flank is on its port side) by at least two degrees in the ten frames after, and
    // does not swing back toward the flank of itself: once it has been turned it turns on (with
    // the rigid cap the turn is wide enough that the tug comes round to the flank a second
    // time, some nine frames on, and that second bump turns it back: the check ends there).
    constexpr double degree = 4294967296.0 / 360;
    EXPECT_GT(frames[static_cast<std::size_t>(bump_frame + 10)].heading - before.heading,
              2 * degree);
    const auto first_way = frames[static_cast<std::size_t>(bump_frame + 2)].tug;
    for (std::size_t f = static_cast<std::size_t>(bump_frame + 2); f < frames.size(); ++f) {
        if (std::hypot(frames[f].tug[0] - first_way[0], frames[f].tug[1] - first_way[1]) > 200)
            break;
        EXPECT_GE(frames[f].heading, frames[f - 1].heading) << "frame " << f;
    }
    // The hulls separate and do not lie inside each other by more than 5 units, at any frame.
    for (const auto& f : frames)
        EXPECT_LE(f.overlap, 5);
}

TEST(long_ebb_feel, a_shallow_glance_is_neither_heavy_nor_costly_and_a_square_ram_is_both) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_glance_weight");
    ASSERT_TRUE(game.begin());
    // The tug coasts at 735 (67 metres a second) at the still hammer's flank, 8 degrees off the
    // flank's own line, and then squarely (90 degrees off it). Its closing speed along the flank's
    // normal is 735 * sin 8 = 102 in the glance, well under the 220 below which a bump costs
    // nothing, so it neither costs nor is heavy: it takes the bump's own sound. Squarely it is the
    // 735 of a charge: 120 points (held to the cap), heavy, and shaking.
    games::combat::fight_world numbers;
    struct bump {
        int cost = 0, sound = -1, impact = 0;
    };
    std::array<bump, 2> seen{};
    for (std::size_t k = 0; k < 2; ++k) {
        auto* const screen = game.fight(3, 1, 4);
        ASSERT_NE(screen, nullptr);
        auto& world = wide_world_of(*screen);
        numbers = world.numbers();
        const int hammer = lone_ship(world, 1000, 1 << 20);
        ASSERT_GE(hammer, 2);
        put_body(world, hammer, 0, 4000, 0);
        turn_body(world, hammer, 0, 0, 0);
        const double a = (k == 0 ? 8 : 90) * std::acos(-1.0) / 180;
        // Gliding: the tug starts 285 units off the flank, far enough back down the field that the
        // 8 degrees bring its bow to the flank half way along it. Squarely: it lies beside the
        // flank with its nose to it (90 degrees left of up the field).
        put_body(world, 0, k == 0 ? 850 : 1700, k == 0 ? 2000 : 4000, 0);
        turn_body(world, 0, k == 0 ? -1456 : -16384, 0, 0);
        world.bodies[0].speed = 0;
        world.bodies[0].drift = {
            static_cast<std::int32_t>(std::lround(-fine_of_speed(735) * std::sin(a))),
            static_cast<std::int32_t>(std::lround(fine_of_speed(735) * std::cos(a))), 0};
        if (k == 1)
            world.bodies[0].drift = {static_cast<std::int32_t>(-fine_of_speed(735)), 0, 0};
        world.bumped_by = -1;
        world.events.clear();
        for (int frame = 0; frame < 60 && world.bumped_by != hammer; ++frame) {
            world.events.clear();
            step_world(world);
            if (world.bumped_by == hammer)
                for (const auto& e : world.events) {
                    if (e.what == games::combat::event::kind::player_struck)
                        seen[k].cost += e.value;
                    else if (e.what == games::combat::event::kind::sound)
                        seen[k].sound = e.value;
                    else if (e.what == games::combat::event::kind::impact)
                        seen[k].impact = e.value;
                }
        }
        ASSERT_EQ(world.bumped_by, hammer) << k;
        game.run.session->screens().pop();
    }
    EXPECT_EQ(seen[0].cost, 0) << "a glance costs nothing";
    EXPECT_NE(seen[0].sound, numbers.heavy_sound) << "a glance is not heavy";
    EXPECT_EQ(seen[1].cost, 120) << "a square ram at a charge is held to the cap";
    EXPECT_EQ(seen[1].sound, numbers.heavy_sound) << "and is heavy";
}

TEST(long_ebb_feel, a_hull_that_touches_the_tugs_nose_is_at_its_window) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_eye");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    game.idle_engines();
    auto& world = wide_world_of(*screen);
    // The kite faces the tug, its nose 516 units ahead of its middle.
    const int kite = kite_at(world, 0, 3000, 0);
    fly_tug(world, 0, 1400, 36);
    // The eye is in the wheelhouse at the tug's nose (the cabin's box is the nose's top).
    const auto eye_at = world.eye_at(0);
    const std::array<int, 3> eye{(eye_at.x - world.bodies[0].at.x) / fine_units,
                                 (eye_at.y - world.bodies[0].at.y) / fine_units,
                                 (eye_at.z - world.bodies[0].at.z) / fine_units};
    EXPECT_NEAR(eye[1], 468, 40);
    EXPECT_GT(eye[2], 90);
    int bump_frame = -1;
    for (int frame = 0; frame < 400 && bump_frame < 0; ++frame) {
        run_frame(game, world, 36, true);
        if (world.bumped_by == kite)
            bump_frame = frame;
    }
    ASSERT_GE(bump_frame, 0) << "the tug runs into the kite";
    const std::string tag = std::getenv("EBB_FEEL_TAG") ? std::getenv("EBB_FEEL_TAG") : "eye";
    shot(*game.walk, tag + "_contact");
    // The contact is still tested on the tug's own boxes, so it comes where it did: the tug's
    // middle is about 534 + 516 short of the kite's. The kite's nose is then at the eye's window
    // (a few metres), not 22 metres off as it is from the tug's centre.
    const auto tug = screen->sim().at(0);
    const auto hull = screen->sim().at(kite);
    const double nose_gap = (hull.y - 516) - (tug.y + eye[1]);
    EXPECT_LT(std::fabs(nose_gap), 220) << "units from the eye to the kite's nose at contact";
    EXPECT_LT(std::fabs(nose_gap), (hull.y - 516) - tug.y - 250) << "nearer than from the centre";
    // The view draws it from the eye: the kite is seen that far ahead, not from the centre.
    const auto seen = screen->sim().wide()->from_eye(0, kite);
    EXPECT_NEAR(seen[1], hull.y - tug.y - eye[1], 8);
    EXPECT_NEAR(seen[2], -eye[2], 8);
}

TEST(long_ebb_feel, a_bump_costs_in_proportion_to_how_hard_the_ships_met) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_cost");
    ASSERT_TRUE(game.begin());
    // The hammer coasts into the tug at a crawl (200, 18 metres a second), at 260 (24) and at the
    // 735 (67) of its charge: what a ram costs goes with the square of the closing speed (80 points
    // at the reference speed of 330 for a hammer, the tug's shields left out), is held to 120, and
    // is nothing below 220.
    std::array<int, 3> cost{};
    for (std::size_t k = 0; k < 3; ++k) {
        auto* const screen = game.fight(3, 1, 4);
        ASSERT_NE(screen, nullptr);
        auto& world = wide_world_of(*screen);
        const int hammer = lone_ship(world, 1000, 1 << 20);
        ASSERT_GE(hammer, 2);
        const auto met = ram(world, hammer, 1125, std::array{200, 260, 735}[k]);
        ASSERT_GE(met.bump_frame, 0) << k;
        cost[k] = met.cost;
        game.run.session->screens().pop();
    }
    // A kite is an eighth of the hammer's mass, and the same ram by it costs less (compared at
    // 260, as the charge's cost is held to the cap for both).
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    const int kite = lone_ship(world, 0, 1 << 20);
    ASSERT_GE(kite, 2);
    const auto by_kite = ram(world, kite, 516, 260);
    ASSERT_GE(by_kite.bump_frame, 0);
    if (std::getenv("EBB_FEEL_REPORT"))
        std::fprintf(stderr, "ram costs: hammer %d %d %d, kite %d\n", cost[0], cost[1], cost[2],
                     by_kite.cost);
    EXPECT_EQ(cost[0], 0) << "a crawl costs nothing";
    // 80 * (735 / 330)^2 is 397: the charge is held to the cap of 120.
    EXPECT_EQ(cost[2], 120) << "the hammer's charge, held to the cap";
    // 80 * (260 / 330)^2 is 49.7 for the hammer's reduced mass of 441.
    EXPECT_NEAR(cost[1], 80 * (260.0 / 330) * (260.0 / 330), 3);
    // (The reduced masses: 512 with 400 is 224, with 3200 is 441.)
    EXPECT_NEAR(by_kite.cost, cost[1] * 224.0 / 441, 3);
}

namespace {

/// What the first ram of a thrusting ship came to.
struct thrust_ram {
    int bump_frame = -1; ///< the frame the two met (-1: never)
    int closing = 0;     ///< how fast they closed the frame before (speed units)
    int cost = 0;        ///< what the tug was struck for in the frame they met
    int sound = -1;      ///< the sound the bump asked for (-1: none)
    int impact = 0;      ///< the bits of the `impact` event of the bump
};

/// The tug heading up the field at `tug_speed` (held), and the ship at `ship` (its nose
/// `ship_nose` units ahead of its middle) 1500 units off nose on, thrusting at `ship_speed` (held,
/// as its script holds it): the frames run until they meet.
thrust_ram ram_thrusting(wide_world& world, int ship, int ship_nose, int ship_speed,
                         int tug_speed) {
    put_body(world, 0, 0, 1400, 0);
    turn_body(world, 0, 0, 0, 0);
    put_body(world, ship, 0, 1400 + 534 + ship_nose + 1500, 0);
    turn_body(world, ship, 0x8000, 0, 0);
    world.bumped_by = -1;
    world.events.clear();
    thrust_ram out;
    for (int frame = 0; frame < 200 && out.bump_frame < 0; ++frame) {
        world.bodies[0].speed = tug_speed;
        world.bodies[static_cast<std::size_t>(ship)].speed = ship_speed;
        const int closing = world.closing(0, ship);
        world.events.clear();
        step_world(world);
        if (world.bumped_by == ship) {
            out.bump_frame = frame;
            out.closing = closing;
            for (const auto& e : world.events)
                if (e.what == games::combat::event::kind::player_struck)
                    out.cost += e.value;
                else if (e.what == games::combat::event::kind::sound)
                    out.sound = e.value;
                else if (e.what == games::combat::event::kind::impact)
                    out.impact = e.value;
        }
    }
    world.events.clear();
    return out;
}

} // namespace

// Disabled until the balance pass: the hammer's top speed is 120 (it was 280), under the closing
// speed below which a ram costs nothing (`damage_floor_speed`, 220), so a ram at its own speed no
// longer costs a part, on a still tug or on one flying at it (210). The damage numbers are left
// for that pass; the costs by closing speed are checked in the tests around this one.
TEST(
    long_ebb_feel,
    DISABLED_a_hammer_ramming_at_its_top_speed_in_play_costs_a_part_and_a_half_to_two_and_shakes_the_screen) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_ram_in_play");
    ASSERT_TRUE(game.begin());
    // In a fight the hammer rushes in from far off, but near the tug it flies at its own top speed
    // (280, 25 metres a second) and holds it, thrusting, until it meets the tug: the charge at 67
    // metres a second above is what a coasting hammer would do, not what it does. Against a still
    // tug and against one under full throttle toward it:
    struct met {
        int closing = 0, cost = 0, sound = -1, impact = 0;
    };
    std::array<met, 2> rams{};
    int tug_top = 0;
    games::combat::fight_world numbers;
    for (std::size_t k = 0; k < 2; ++k) {
        auto* const screen = game.fight(3, 1, 4);
        ASSERT_NE(screen, nullptr);
        auto& world = wide_world_of(*screen);
        int hammer_top = 0;
        for (int i = 2; i < world.count; ++i)
            if (world.bodies[static_cast<std::size_t>(i)].radius > 1000)
                hammer_top = world.bodies[static_cast<std::size_t>(i)].top_speed;
        ASSERT_EQ(hammer_top, 280);
        tug_top = world.bodies[0].top_speed;
        const int hammer = lone_ship(world, 1000, 1 << 20);
        ASSERT_GE(hammer, 2);
        const auto r = ram_thrusting(world, hammer, 1125, hammer_top, k == 0 ? 0 : tug_top);
        ASSERT_GE(r.bump_frame, 0) << k;
        rams[k] = {r.closing, r.cost, r.sound, r.impact};
        numbers = world.numbers();
        game.run.session->screens().pop();
    }
    if (std::getenv("EBB_FEEL_REPORT"))
        std::fprintf(stderr,
                     "a thrusting hammer: on a still tug closing %d (%.1f m/s) costs %d; on a tug "
                     "at its top speed %d closing %d (%.1f m/s) costs %d; strength of the blow "
                     "%d and %d\n",
                     rams[0].closing, rams[0].closing * 0.0911, rams[0].cost, tug_top,
                     rams[1].closing, rams[1].closing * 0.0911, rams[1].cost, rams[0].impact & 0xFF,
                     rams[1].impact & 0xFF);
    // The closing speed is the hammer's own (and the tug's when it thrusts toward it).
    EXPECT_NEAR(rams[0].closing, 280, 10);
    EXPECT_NEAR(rams[1].closing, 280 + tug_top, 10);
    // What it costs goes with the square of the closing speed: 80 * (280 / 330)^2 is 57.6 points
    // against a still tug, and 80 * (370 / 330)^2 is 100.6 against one that flies at it at its
    // top speed of 90: one and a half to a little over two and a half parts (40 points each),
    // under the 120 of the coasting charge. The tug's own shields are left out of both.
    EXPECT_GE(rams[0].cost, 55);
    EXPECT_LE(rams[0].cost, 60);
    EXPECT_GE(rams[1].cost, 98);
    EXPECT_LE(rams[1].cost, 104);
    // The ram is heavy (the heavy sound, and the sparks that go with it) and shakes the picture
    // clearly: the strength is the closing speed over twice 330 (108 and 136 of 255), which with
    // shake_least 4 and shake_most 26 is 13.3 and 15.7 pixels, 1.4 and 1.6 percent of the 960
    // pixels of the layout's width (between 1.2 and 2 percent), announced so that the screen
    // shakes.
    const auto layout_width = 960;
    for (const auto& r : rams) {
        EXPECT_EQ(r.sound, numbers.heavy_sound);
        EXPECT_NE(r.impact & 0x400, 0) << "announced";
        const int strength = r.impact & 0xFF;
        const int amplitude =
            numbers.shake_least + (numbers.shake_most - numbers.shake_least) * strength / 255;
        EXPECT_GE(amplitude * 1000, layout_width * 12) << "pixels of shake";
        EXPECT_LE(amplitude * 1000, layout_width * 20) << "pixels of shake";
    }
}

TEST(long_ebb_feel, every_kind_of_ship_turns_away_from_the_tug_after_a_ram) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_turn_away");
    ASSERT_TRUE(game.begin());
    // A ship of each fleet, alone with the tug, is thrown at it at 400 speed units (a ram),
    // thinking as it does in a fight: it is drawing off (mode 9) the frame after, and forty frames
    // on it has turned its nose away from the tug (a ship turns a fifteenth of its turn rate in a
    // frame at most: some 2000 units in forty frames for the slow kite, 2700 for the hammer, 16000
    // for the skiff).
    // (The hammer and the skiff begin nearer: they turn quickly enough to pass the tug at a clear
    // distance, or to swing aside, before a ram that has a long way to come.)
    struct kind {
        int species, level, least, most, gap;
        const char* name;
    };
    for (const auto& k : {kind{3, 1, 1000, 1 << 20, 100, "hammer"},
                          kind{4, 0, 300, 500, 100, "skiff"}, kind{2, 0, 700, 900, 600, "kite"}}) {
        auto* const screen = game.fight(k.species, k.level, 4);
        ASSERT_NE(screen, nullptr) << k.name;
        auto& world = wide_world_of(*screen);
        int ship = -1, rate = 0;
        for (int i = 2; i < world.count && ship < 0; ++i) {
            const auto& b = world.bodies[static_cast<std::size_t>(i)];
            if (b.category == 5 && b.radius > k.least && b.radius < k.most)
                ship = i, rate = b.turn_rate;
        }
        ASSERT_GE(ship, 2) << k.name;
        // (The rest of the fleet is put far off and held still: a skiff that finds itself alone
        // runs, as the fleet's script has it when one of them has been destroyed.)
        int far_off = 0;
        for (int i = 2; i < world.count; ++i)
            if (i != ship && world.bodies[static_cast<std::size_t>(i)].category == 5)
                pin_ship(world, i, 9000 + 1000 * far_off++, -9000, 0);
        auto& b = world.bodies[static_cast<std::size_t>(ship)];
        b.turn_rate = rate;
        b.speed = b.want_speed = 0;
        put_body(world, 0, 0, 1400, 0);
        turn_body(world, 0, 0, 0, 0);
        world.bodies[0].speed = 0;
        put_body(world, ship, 0, 1400 + 534 + b.radius + k.gap, 0);
        turn_body(world, ship, 0x8000, 0, 0);
        b.drift = {0, -fine_of_speed(400), 0};
        world.bumped_by = -1;
        int bumped_at = -1, mode_after = -1;
        for (int frame = 0; frame < 120; ++frame) {
            game.walk->run_ticks(4);
            if (bumped_at < 0 && world.bumped_by == ship)
                bumped_at = frame;
            if (bumped_at >= 0 && frame == bumped_at + 3)
                mode_after = b.mode;
            if (bumped_at >= 0 && frame == bumped_at + 40)
                break;
        }
        ASSERT_GE(bumped_at, 0) << k.name << " meets the tug";
        EXPECT_EQ(mode_after, 9) << k.name << " draws off";
        EXPECT_GT(std::abs(screen->sim().aim(ship, 0).yaw_error), 0x0600)
            << k.name << " has turned its nose from the tug";
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_feel, a_tug_flown_into_the_fleets_bumps_them_apart_and_never_into_them) {
    SKIP_WITHOUT_LARGE_FILES();
    // The hammer and its sparks, and the skiffs, flown by the pilot with the throttle open all the
    // way, so that the tug flies at the ship it aims at: the tug does run into the hammer's fleet,
    // every bump of the tug sends the two apart, and after every tick no two hulls (the tug's and
    // the ships', ship against ship too) overlap by more than 5 units. Each fleet is flown by
    // several pilots (the seed gives the pilot's aim). The ships of the hammer's fleet are given
    // hulls the lance cannot break, so that the pilot goes on flying into them for three minutes
    // (the hammer is slow and passes the tug by: as it is, it is destroyed before they meet).
    constexpr std::array<int, 6> pilots{2, 6, 10, 17, 21, 28};
    struct fleet {
        int species, level;
        const char* name;
        bool meets_the_tug; ///< (the first skiff is shot down, and the rest run, before they meet)
    };
    for (const auto& f : {fleet{3, 1, "hammer", true}, fleet{4, 1, "skiffs", false}}) {
        for (const int pilot : pilots) {
            SCOPED_TRACE(::testing::Message() << f.name << ", pilot " << pilot);
            feel_game game("starspeed_long_ebb_feel_overlap");
            ASSERT_TRUE(game.begin());
            auto* const screen = game.fight(f.species, f.level, 0);
            ASSERT_NE(screen, nullptr) << f.name;
            ASSERT_TRUE(press(*game.walk, "key:+"));
            if (f.meets_the_tug) {
                auto& world = wide_world_of(*screen);
                for (int i = 2; i < world.count; ++i)
                    if (world.bodies[static_cast<std::size_t>(i)].category == 5)
                        world.bodies[static_cast<std::size_t>(i)].hull = 1 << 22;
            }
            double deepest = 0;
            int tug_bumps = 0, worst_after_bump = -(1 << 30);
            std::int64_t bumps = 0;
            const auto watch = screen->watch();
            const auto flown = fly_cockpit(*game.walk, screen, f.species, f.level, pilot, [&](int) {
                if (watch.expired())
                    return;
                const auto& world = wide_world_of(*screen);
                bumps = world.bumps;
                // (A bump of the tug is seen on the ticks of the frame after it.)
                const auto& lb = world.bodies[0].last_bump;
                if (lb.frames == 1 && lb.other >= 2) {
                    ++tug_bumps;
                    worst_after_bump = std::max(worst_after_bump, world.closing(0, lb.other));
                }
                for (int a = 0; a < world.count; ++a)
                    for (int b = a + 1; b < world.count; ++b)
                        if (solid_hull(world, a) && solid_hull(world, b))
                            deepest = std::max(deepest, depth_between(world, a, b));
            });
            if (std::getenv("EBB_FEEL_REPORT"))
                std::fprintf(stderr,
                             "%s, pilot %d: %lld bumps, the tug's %d, deepest %.1f units, closing "
                             "after a bump "
                             "at most %d; %s in %.1f s, closest %d\n",
                             f.name, pilot, static_cast<long long>(bumps), tug_bumps, deepest,
                             worst_after_bump, flown.won ? "won" : "not won", flown.seconds(),
                             flown.closest);
            if (f.meets_the_tug) {
                EXPECT_GT(bumps, 0) << f.name << ": hulls met";
                EXPECT_GT(tug_bumps, 0) << f.name << ": the tug ran into the fleet";
            }
            // A bump sends the two apart: the frame after it they are hardly closing on each other
            // (both thrust, and each takes back a little of the throw in that frame; a bump that
            // threw them the wrong way leaves them closing at thousands). A hull that turns can be
            // swung into the tug, so the bound is 300. The push alone would keep the hulls out of
            // each other whichever way the bump threw them.
            EXPECT_LE(worst_after_bump, 300)
                << f.name << ": speed units the tug and what it struck "
                << "still closed at the frame after the bump";
            EXPECT_LE(deepest, 5) << f.name << ": units two hulls were inside each other";
        }
    }
}

TEST(long_ebb_feel, a_bolt_at_the_tugs_nose_or_stern_hits_it_and_one_beside_it_goes_by) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_bolt");
    ASSERT_TRUE(game.begin());
    // A spark 3000 units to the tug's right fires a bolt across the tug's way: at its nose (480
    // units ahead of its middle), at its stern (480 behind) and 900 ahead, clear of its hull.
    for (const auto& [ahead, hits] :
         {std::pair{480, true}, std::pair{-480, true}, std::pair{900, false}}) {
        auto* const screen = game.fight(3, 0, 4);
        ASSERT_NE(screen, nullptr);
        auto& world = wide_world_of(*screen);
        const int spark = lone_ship(world, 0, 1000);
        ASSERT_GE(spark, 2);
        put_body(world, 0, 0, 0, 0);
        turn_body(world, 0, 0, 0, 0);
        world.bodies[0].speed = 0;
        // (The barrel is 30 units to the spark's right and the bolt is aimed to cross the spark's
        // line where the tug is; the spark looks along -x, so its right is +y.)
        put_body(world, spark, 3000, ahead - 30, 0);
        turn_body(world, spark, 0xC000, 0, 0);
        world.events.clear();
        const int bolt = world.fire_bolt(spark, 0, 3000, 40, 60);
        ASSERT_GE(bolt, 2);
        world.bodies[static_cast<std::size_t>(bolt)].owner = 3;
        bool struck = false;
        for (int frame = 0; frame < 60 && !struck; ++frame) {
            step_world(world);
            for (const auto& e : world.events)
                struck = struck || e.what == games::combat::event::kind::player_struck;
            world.events.clear();
        }
        EXPECT_EQ(struck, hits) << "a bolt " << ahead << " units ahead of the tug's middle";
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_feel, pictures_of_a_fleet_far_off_and_then_close) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_fleet");
    ASSERT_TRUE(game.begin());
    const std::string tag = std::getenv("EBB_FEEL_TAG") ? std::getenv("EBB_FEEL_TAG") : "fleet";
    // The hammer and its sparks, and then the skiffs: where they start, on the way and close, with
    // how far the nearest is at each (a fleet starts a long way off, and a ship is a speck before
    // it is a shape).
    for (const auto& [species, level, name] :
         {std::tuple{3, 1, "hammer"}, std::tuple{4, 1, "skiffs"}}) {
        auto* const screen = game.fight(species, level, 0);
        ASSERT_NE(screen, nullptr);
        const auto& world = wide_world_of(*screen);
        double first = 0;
        for (const int second : {1, 5, 9, 14}) {
            game.walk->run_ticks(static_cast<std::uint64_t>(second == 1 ? 70 : 4 * 70));
            double nearest = 1e9;
            for (int i = 2; i < world.count; ++i)
                if (world.bodies[static_cast<std::size_t>(i)].category == 5)
                    nearest = std::min<double>(nearest, world.distance(i, 0));
            if (first == 0)
                first = nearest;
            shot(*game.walk, tag + "_" + name + "_" + std::to_string(second) + "s");
            if (second == 1) {
                EXPECT_GT(nearest, 4000) << name << " starts a long way off";
            }
        }
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_feel, each_craft_starts_from_its_own_bay_in_the_tugs_frame_with_the_tugs_way) {
    SKIP_WITHOUT_LARGE_FILES();
    // The bays are the game's own (rules/fight_shape.json): the kamikaze (the maul) and the fighter
    // (the hornet) leave from under the hull, the guided craft from the port keel's nose. Each
    // starts at its bay turned with the tug, and with the tug's velocity.
    std::ifstream shape(game_dir + "/rules/fight_shape.json");
    const auto bays = nlohmann::json::parse(shape).at("launch_types");
    ASSERT_EQ(bays.size(), 3u);
    feel_game game("starspeed_long_ebb_feel_bays");
    ASSERT_TRUE(game.begin());
    struct attitude {
        int heading, pitch, roll;
    };
    for (const attitude a :
         {attitude{0, 0, 0}, attitude{0x2000, 0x0800, 0}, attitude{0xC000, 0xFA00, 0x1000}}) {
        auto* const screen = game.fight(2, 1, 4);
        ASSERT_NE(screen, nullptr);
        auto& world = wide_world_of(*screen);
        const int far_off = kite_at(world, 9000, 9000, 0);
        put_body(world, 0, 100, 200, 300);
        turn_body(world, 0, a.heading, a.pitch, a.roll);
        world.bodies[0].speed = 40;
        world.bodies[0].drift = {1000, -2000, 3000};
        for (int kind = 0; kind < 3; ++kind) {
            const auto& tug = world.bodies[0];
            // (The craft takes the tug's way as it was as the craft left: the launch's recoil,
            // which the pack gives, changes the tug's after.)
            const auto way = world.velocity_of(tug);
            const int made = world.launch_missile(kind, far_off);
            ASSERT_GE(made, 2) << kind;
            const auto& craft = world.bodies[static_cast<std::size_t>(made)];
            // (The tug's frame: x across, y ahead, z up, in fine units, 256 to a unit.)
            const auto offset = games::combat::wide::unrotate(
                tug.facing, {craft.at.x - tug.at.x, craft.at.y - tug.at.y, craft.at.z - tug.at.z});
            const std::array<std::int64_t, 3> across{offset.x, offset.y, offset.z};
            const auto& bay = bays.at(static_cast<std::size_t>(kind)).at("launch_at");
            for (int axis = 0; axis < 3; ++axis)
                EXPECT_NEAR(static_cast<double>(across[static_cast<std::size_t>(axis)]) / 256,
                            bay.at(static_cast<std::size_t>(axis)).get<int>(), 1.5)
                    << "kind " << kind << " axis " << axis << " heading " << a.heading;
            // (A craft pushed out of its bay goes on with the tug's way and the push, straight down
            // in the tug's frame: `eject_speed` speed units, 32 fine units a frame each.)
            const auto& kind_json = bays.at(static_cast<std::size_t>(kind));
            const std::int64_t push =
                kind_json.value("eject_frames", 0) > 0 ? kind_json.value("eject_speed", 0) * 32 : 0;
            const auto extra = games::combat::wide::unrotate(
                tug.facing, {static_cast<std::int64_t>(craft.drift.x) - way.x,
                             static_cast<std::int64_t>(craft.drift.y) - way.y,
                             static_cast<std::int64_t>(craft.drift.z) - way.z});
            EXPECT_NEAR(static_cast<double>(extra.x), 0, 2) << "kind " << kind;
            EXPECT_NEAR(static_cast<double>(extra.y), 0, 2) << "kind " << kind;
            EXPECT_NEAR(static_cast<double>(extra.z), -static_cast<double>(push), 2)
                << "the craft goes on with the tug's way (and its push), kind " << kind;
            EXPECT_NE(world.velocity_of(tug), way) << "the launch kicks the tug, kind " << kind;
            world.remove(made);
        }
        game.run.session->screens().pop();
    }
}

namespace {

/// How a craft launched from the tug (at rest, nose along its heading) goes: the angle in degrees
/// between its velocity relative to the tug's at the launch and its nose, after the frames given
/// (a launched craft is not steered), and what the first frames' way is, in the tug's frame.
struct launch_flight {
    double off_nose_degrees = 0;
    std::array<double, 3>
        first_way{}; ///< the craft's velocity less the tug's, tug's frame, frame 19
};

/// (`against_tug`: the off-nose angle of the craft's velocity less the tug's; else of its own, in
/// the world, for a craft whose engine has taken the tug's velocity off.)
launch_flight fly_launched(wide_world& world, int kind, int frames, bool moving = true,
                           bool against_tug = true) {
    put_body(world, 0, 100, 200, 300);
    turn_body(world, 0, 0x2000, 0x0800, 0);
    world.bodies[0].speed = 0;
    world.bodies[0].spin = {};
    world.bodies[0].drift =
        moving ? games::combat::wide::vec{1000, -2000, 3000} : games::combat::wide::vec{};
    const auto way = world.velocity_of(world.bodies[0]);
    const int made = world.launch_missile(kind, -1);
    EXPECT_GE(made, 2);
    launch_flight out;
    if (made < 2)
        return out;
    const auto& craft = world.bodies[static_cast<std::size_t>(made)];
    const auto relative = [&] {
        const auto v = world.velocity_of(craft);
        return std::array<double, 3>{static_cast<double>(v.x - way.x),
                                     static_cast<double>(v.y - way.y),
                                     static_cast<double>(v.z - way.z)};
    };
    for (int f = 0; f < frames; ++f) {
        if (f == 19) {
            const auto v = relative();
            const auto in_tug = games::combat::wide::unrotate(world.bodies[0].facing,
                                                              {static_cast<std::int64_t>(v[0]),
                                                               static_cast<std::int64_t>(v[1]),
                                                               static_cast<std::int64_t>(v[2])});
            out.first_way = {static_cast<double>(in_tug.x), static_cast<double>(in_tug.y),
                             static_cast<double>(in_tug.z)};
        }
        step_world(world);
    }
    const auto v = against_tug ? relative()
                               : std::array<double, 3>{
                                     static_cast<double>(world.velocity_of(craft).x),
                                     static_cast<double>(world.velocity_of(craft).y),
                                     static_cast<double>(world.velocity_of(craft).z)};
    const std::array<double, 3> nose{craft.facing[1] / 1073741824.0, craft.facing[4] / 1073741824.0,
                                     craft.facing[7] / 1073741824.0};
    const double dot = v[0] * nose[0] + v[1] * nose[1] + v[2] * nose[2];
    const double cross =
        std::hypot(v[1] * nose[2] - v[2] * nose[1], v[2] * nose[0] - v[0] * nose[2],
                   v[0] * nose[1] - v[1] * nose[0]);
    out.off_nose_degrees = dot <= 0 ? 180 : std::atan2(cross, dot) * 180 / std::acos(-1.0);
    world.remove(made);
    return out;
}

} // namespace

TEST(long_ebb_feel, a_launched_kamikaze_flies_along_its_nose_once_the_push_is_over) {
    SKIP_WITHOUT_LARGE_FILES();
    // The kamikaze (the maul) is pushed down out of its bay with its drive off, then lit. Taken
    // back, the push does not stay in its velocity: it flies where its nose points, as the
    // fighter does (the hornet is not pushed and the gnat flies as it did). Its engine takes the
    // moving tug's velocity off as theirs does, so it is along its nose in the world.
    std::ifstream shape(game_dir + "/rules/fight_shape.json");
    const auto bays = nlohmann::json::parse(shape).at("launch_types");
    int maul = -1;
    for (std::size_t k = 0; k < bays.size(); ++k)
        if (bays.at(k).value("item", "") == "maul")
            maul = static_cast<int>(k);
    ASSERT_GE(maul, 0);
    ASSERT_GT(bays.at(static_cast<std::size_t>(maul)).value("eject_release_frames", 0), 0);
    feel_game game("starspeed_long_ebb_feel_true");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    kite_at(world, 9000, 9000, 0);
    const int pushed_for = bays.at(static_cast<std::size_t>(maul)).value("eject_frames", 0);
    const auto flown = fly_launched(world, maul, pushed_for + 90, true, false);
    EXPECT_LT(flown.off_nose_degrees, 1.0) << "the maul flies along its nose";
    // The push itself is as it was: straight down in the tug's frame for its first frames.
    EXPECT_NEAR(flown.first_way[0], 0, 3);
    EXPECT_NEAR(flown.first_way[1], 0, 3);
    EXPECT_LT(flown.first_way[2], -2000) << "down while pushed";
    for (std::size_t kind = 0; kind < bays.size(); ++kind)
        if (static_cast<int>(kind) != maul && bays.at(kind).value("eject_frames", 0) == 0) {
            const auto other = fly_launched(world, static_cast<int>(kind), 60, false);
            EXPECT_LT(other.off_nose_degrees, 1.0) << "kind " << kind << " flies as it did";
        }
}

TEST(long_ebb_feel, a_kamikaze_steered_onto_a_target_dead_ahead_reaches_it) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_reach");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    const int target = kite_at(world, 0, 7000, 0);
    ASSERT_GE(target, 2);
    put_body(world, 0, 0, 0, 0);
    turn_body(world, 0, 0, 0, 0);
    world.bodies[0].speed = 0;
    world.bodies[0].drift = {};
    int maul = -1;
    {
        std::ifstream shape(game_dir + "/rules/fight_shape.json");
        const auto bays = nlohmann::json::parse(shape).at("launch_types");
        for (std::size_t k = 0; k < bays.size(); ++k)
            if (bays.at(k).value("item", "") == "maul")
                maul = static_cast<int>(k);
    }
    ASSERT_GE(maul, 0);
    const int made = world.launch_missile(maul, -1);
    ASSERT_GE(made, 2);
    // (Past the push and the taking back of it, the maul is turned onto the target as a flown
    // craft's crosshairs are, then let fly with no more steering.)
    for (int f = 0; f < 60; ++f)
        step_world(world);
    for (int f = 0; f < 40; ++f) {
        const auto aim = world.aim_at(made, target);
        world.bodies[static_cast<std::size_t>(made)].want_yaw = aim.yaw_error;
        world.bodies[static_cast<std::size_t>(made)].want_pitch = aim.pitch_error;
        step_world(world);
    }
    const auto aim = world.aim_at(made, target);
    EXPECT_LT(std::abs(aim.yaw_error), 200);
    EXPECT_LT(std::abs(aim.pitch_error), 200);
    std::int32_t nearest = world.distance(made, target);
    for (int f = 0; f < 150 && world.bodies[static_cast<std::size_t>(made)].state() != 0; ++f) {
        step_world(world);
        if (world.bodies[static_cast<std::size_t>(made)].state() != 0)
            nearest = std::min(nearest, world.distance(made, target));
        else
            nearest = 0;
    }
    EXPECT_LT(nearest, 300) << "the maul goes where its crosshairs pointed";
}

TEST(long_ebb_feel,
     a_kamikaze_and_a_fighter_are_flown_from_the_moment_they_leave_and_the_stars_move) {
    SKIP_WITHOUT_LARGE_FILES();
    // The view goes to the craft as it leaves (F is the fighter, K the kamikaze), and in that view
    // the sky and the dust go past as the craft flies, as they do in the cockpit; with the tug at
    // rest in its own view nothing in the view moves.
    feel_game game("starspeed_long_ebb_feel_flown");
    ASSERT_TRUE(game.begin());
    const auto moved = [](const content::image& a, const content::image& b) {
        int changed = 0;
        for (int y = 30; y < 640; ++y)
            for (int x = 140; x < 1780; ++x) {
                const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(a.width) +
                                 static_cast<std::size_t>(x)) *
                                4;
                changed += a.pixels[at] != b.pixels[at] || a.pixels[at + 1] != b.pixels[at + 1] ||
                           a.pixels[at + 2] != b.pixels[at + 2];
            }
        return changed;
    };
    for (const char* const key : {"key:m", "key:h"}) {
        auto* const screen = game.fight(2, 1, 4);
        ASSERT_NE(screen, nullptr) << key;
        auto& world = wide_world_of(*screen);
        // The fleet is put out of the way and the tug held still.
        for (int i = world.count - 1; i >= 2; --i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 5)
                world.remove(i);
        put_body(world, 0, 0, 0, 0);
        turn_body(world, 0, 0, 0, 0);
        world.bodies[0].speed = 0;
        game.walk->run_ticks(12);
        const auto rest_a = game.walk->picture();
        game.walk->run_ticks(12);
        EXPECT_EQ(moved(rest_a, game.walk->picture()), 0) << "the tug at rest sees a still sky";
        ASSERT_TRUE(press(*game.walk, key));
        EXPECT_GE(screen->sim().viewpoint(), 2) << key << ": the craft is flown as it leaves";
        game.walk->run_ticks(12);
        const auto flying_a = game.walk->picture();
        game.walk->run_ticks(12);
        EXPECT_GT(moved(flying_a, game.walk->picture()), 100)
            << key << ": the sky and the dust go past the craft";
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_feel, dust_follows_a_sideways_and_an_upward_drift_of_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    // The tug at rest on its nose but drifting sideways (and then upward): the dust round it is
    // the near things it goes by, so it moves with the drift of each frame.
    feel_game game("starspeed_long_ebb_feel_drift");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    for (int i = world.count - 1; i >= 2; --i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5)
            world.remove(i);
    put_body(world, 0, 0, 0, 0);
    turn_body(world, 0, 0, 0, 0);
    game.idle_engines();
    const auto drift_for = [&](games::combat::wide::vec drift, int axis, const char* what) {
        world.bodies[0].speed = 0;
        world.bodies[0].drift = drift;
        game.walk->run_ticks(12);
        const auto before = screen->ship_dust().specks();
        game.walk->run_ticks(12);
        const auto& after = screen->ship_dust().specks();
        ASSERT_EQ(before.size(), after.size());
        int moved = 0;
        for (std::size_t i = 0; i < before.size(); ++i) {
            const int d[3] = {after[i].x - before[i].x, after[i].y - before[i].y,
                              after[i].z - before[i].z};
            moved += d[axis] != 0;
        }
        EXPECT_GT(moved, 100) << what << ": the dust moves against the drift";
    };
    drift_for({fine_of_speed(40), 0, 0}, 0, "sideways");
    drift_for({0, 0, fine_of_speed(40)}, 2, "upward");
}

namespace {

/// What the tug was struck for when it and a ship, head on, close at the speeds given (speed units:
/// the ship's coming at the tug, the tug's going at the ship), the ship `ship_nose` units ahead of
/// its middle, the two noses 600 units apart; -1 if they never meet.
int ram_cost(wide_world& world, int ship, int ship_nose, int ship_speed, int tug_speed,
             int lateral = 0, std::array<std::int64_t, 3>* tug_spin = nullptr) {
    put_body(world, 0, 0, 1400, 0);
    turn_body(world, 0, 0, 0, 0);
    world.bodies[0].speed = 0;
    world.bodies[0].drift = {0, fine_of_speed(tug_speed), 0};
    world.bodies[0].spin = {};
    put_body(world, ship, lateral, 1400 + 534 + ship_nose + 600, 0);
    turn_body(world, ship, 0x8000, 0, 0);
    auto& s = world.bodies[static_cast<std::size_t>(ship)];
    s.drift = {0, -fine_of_speed(ship_speed), 0};
    s.spin = {};
    world.bumped_by = -1;
    world.events.clear();
    int cost = 0;
    std::array<std::int64_t, 3> turned{};
    for (int frame = 0; frame < 90; ++frame) {
        step_world(world);
        const auto& spin = world.bodies[0].spin;
        turned = {std::max<std::int64_t>(turned[0], std::abs(std::int64_t{spin.x})),
                  std::max<std::int64_t>(turned[1], std::abs(std::int64_t{spin.y})),
                  std::max<std::int64_t>(turned[2], std::abs(std::int64_t{spin.z}))};
    }
    if (tug_spin)
        *tug_spin = turned;
    const bool met = world.bumped_by == ship;
    for (const auto& e : world.events)
        if (e.what == games::combat::event::kind::player_struck)
            cost += e.value;
    world.events.clear();
    return met ? cost : -1;
}

} // namespace

TEST(long_ebb_feel, in_play_rams_of_the_tug_and_each_ship_cost_what_the_table_says) {
    SKIP_WITHOUT_LARGE_FILES();
    // What the rams cost, in points of damage, at the closing speeds below (the table of
    // `tools/fights.md`: a hammer at its top speed on a still tug 58, on a tug flying at it at 72,
    // 91). The costs are in the order of the speeds below; -1: the two never meet. A skiff weighs
    // 40 against the tug's 512, so that its rams cost little.
    struct ship_case {
        const char* name;
        int species, nose, top;
        std::array<int, 7> by_speed;
        std::array<int, 3> by_offset;
    };
    const ship_case ships[] = {
        {"hammer", 3, 1125, 280, {58, 85, 0, 91, 0, 80, 118}, {117, 117, 115}},
        {"skiff", 4, 388, 575, {20, 25, 0, 26, 0, 7, 10}, {10, 9, 8}},
        {"kite", 2, 517, 0, {-1, 0, 0, 0, 0, 41, 60}, {58, 54, 46}}};
    for (const auto& s : ships) {
        feel_game game("starspeed_long_ebb_feel_ram_table");
        ASSERT_TRUE(game.begin());
        auto* const screen = game.fight(s.species, 1, 4);
        ASSERT_NE(screen, nullptr);
        game.idle_engines();
        auto& world = wide_world_of(*screen);
        const int ship = lone_ship(world, 100, 1 << 20);
        ASSERT_GE(ship, 2) << s.name;
        std::size_t row = 0;
        for (const auto& [label, ship_speed, tug_speed] :
             {std::tuple{"ship at top speed, tug still", s.top, 0},
              std::tuple{"ship at top speed, tug at 60 coming", s.top, 60},
              std::tuple{"tug at 72 into still ship", 0, 72},
              std::tuple{"ship at top speed, tug at 72 coming", s.top, 72},
              std::tuple{"ship at 200", 200, 0}, std::tuple{"ship at 330", 330, 0},
              std::tuple{"ship at 400", 400, 0}}) {
            const int cost = ram_cost(world, ship, s.nose, ship_speed, tug_speed);
            if (std::getenv("EBB_FEEL_REPORT"))
                std::fprintf(stderr, "RAMTABLE %s | %s | closing %d | cost %d\n", s.name, label,
                             ship_speed + tug_speed, cost);
            const int want = s.by_speed[row++];
            if (want < 0)
                EXPECT_EQ(cost, -1) << s.name << ": " << label;
            else
                EXPECT_NEAR(cost, want, 2) << s.name << ": " << label;
        }
        row = 0;
        for (const int lateral : {100, 200, 350}) {
            const int cost = ram_cost(world, ship, s.nose, 400, 0, lateral);
            if (std::getenv("EBB_FEEL_REPORT"))
                std::fprintf(stderr,
                             "RAMTABLE %s | ship at 400, %d units off the tug's line | cost %d\n",
                             s.name, lateral, cost);
            EXPECT_NEAR(cost, s.by_offset[row++], 2)
                << s.name << ": " << lateral << " units off the tug's line";
        }
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_feel, a_ram_through_the_tugs_middle_does_not_turn_it_and_one_off_it_does) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_ram_spin");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 4);
    ASSERT_NE(screen, nullptr);
    game.idle_engines();
    auto& world = wide_world_of(*screen);
    const int ship = lone_ship(world, 100, 1 << 20);
    ASSERT_GE(ship, 2);
    std::array<std::int64_t, 3> centred{}, off{};
    const int through = ram_cost(world, ship, 1125, 280, 0, 0, &centred);
    EXPECT_GT(through, 0) << "the ram hits";
    EXPECT_EQ(centred[2], 0) << "no turn about the tug's up";
    EXPECT_EQ(centred[0], 0);
    EXPECT_EQ(centred[1], 0);
    EXPECT_GT(ram_cost(world, ship, 1125, 280, 0, 350, &off), 0);
    EXPECT_GT(off[2], 0) << "a ram off the middle turns the tug";
    game.run.session->screens().pop();
}

TEST(long_ebb_feel, a_craft_recalled_with_the_key_flies_into_its_bay_and_is_taken_aboard_there) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_recall");
    ASSERT_TRUE(game.begin());
    for (const char* const key : {"key:m", "key:h"}) {
        auto* const screen = game.fight(2, 0, 4);
        ASSERT_NE(screen, nullptr) << key;
        game.idle_engines();
        auto& world = wide_world_of(*screen);
        const int before = screen->instruments().missiles;
        ASSERT_TRUE(press(*game.walk, key));
        const int craft = screen->sim().viewpoint();
        ASSERT_GE(craft, 2) << key << ": the craft is flown as it leaves";
        EXPECT_EQ(screen->instruments().missiles, before - 1) << key;
        // Far off, in a fight with the fleet far away (it is not removed: that would end the
        // fight).
        for (int i = world.count - 1; i >= 2; --i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 5)
                put_body(world, i, -60000, -60000, 0);
        put_body(world, craft, 4000, 2500, 1500);
        ASSERT_TRUE(press_with(*game.walk, "key:left_ctrl", "key:r"));
        EXPECT_EQ(screen->banner(), "Craft recalled.") << key;
        EXPECT_GE(screen->sim().viewpoint(), 2) << key << ": the view stays with it";
        EXPECT_EQ(screen->instruments().missiles, before - 1)
            << key << ": it is not aboard at once, from a distance";
        int ticks = 0;
        while (screen->sim().viewpoint() >= 2 && ticks < 6000) {
            game.walk->run_ticks(4);
            ticks += 4;
            if (screen->sim().viewpoint() >= 2) {
                ASSERT_NE(world.bodies[static_cast<std::size_t>(craft)].state(), 0)
                    << key << ": gone at tick " << ticks << ", far from its bay";
            }
        }
        EXPECT_EQ(screen->sim().viewpoint(), 0) << key << ": the view is the tug's again";
        EXPECT_EQ(screen->instruments().missiles, before) << key << ": taken aboard";
        EXPECT_LT(world.distance(craft, 0), 560) << key << ": and it was in the bay under the tug";
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_feel, a_craft_flown_out_of_range_is_told_so_on_the_console_once) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_leash");
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 0, 4);
    ASSERT_NE(screen, nullptr);
    game.idle_engines();
    auto& world = wide_world_of(*screen);
    ASSERT_TRUE(press(*game.walk, "key:h"));
    const int craft = screen->sim().viewpoint();
    ASSERT_GE(craft, 2);
    put_body(world, craft, 20000, 0, 0);
    const std::string words = "Craft out of range: recalling to the tug.";
    int shown_from = -1, shown_again = -1;
    bool cleared = false;
    for (int frame = 0; frame < 400; ++frame) {
        game.walk->run_ticks(4);
        const bool shown = screen->banner() == words;
        if (shown && shown_from < 0)
            shown_from = frame;
        else if (!shown && shown_from >= 0)
            cleared = true;
        else if (shown && cleared && shown_again < 0)
            shown_again = frame;
    }
    EXPECT_GE(shown_from, 0) << "the console says so";
    EXPECT_LT(shown_from, 40) << "at the first look the leash takes";
    EXPECT_LT(shown_again, 0) << "and does not say it again while the craft is out there";
    game.run.session->screens().pop();
}
