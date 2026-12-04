// How the fights of The Long Ebb feel: a craft the tug launches clears the tug and is not
// destroyed by it, the tug rebounds from what it runs into, and the ships are seen from far off.
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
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
        if (!press(*walk, "key:return") || walk->screen_name() != "talk" ||
            !leave_the_talk(*walk, *run.session) || walk->screen_name() != "chart")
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

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

/// The distance between two objects' centres.
double apart(const games::combat::object& a, const games::combat::object& b) {
    return std::hypot(std::hypot(a.x - b.x, a.y - b.y), a.z - b.z);
}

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

/// Puts the ship at `i` `distance` units from the tug at `degrees` to the right of its heading,
/// nose to the tug, and holds the tug still.
void place_ship(games::combat::world& world, int i, double distance, double degrees) {
    auto& o = world.objects[static_cast<std::size_t>(i)];
    const double a = degrees * std::acos(-1.0) / 180;
    o.x = o.previous_x = static_cast<std::int16_t>(std::lround(distance * std::sin(a)));
    o.y = o.previous_y = static_cast<std::int16_t>(std::lround(distance * std::cos(a)));
    o.z = o.previous_z = 0;
    o.heading = static_cast<std::uint16_t>(0x8000 + std::lround(degrees / 360 * 65536));
    o.speed = 0;
}

} // namespace

TEST(long_ebb_feel, pictures_of_a_ship_off_the_view_axis) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_edge");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = const_cast<games::combat::world&>(screen->world());
    int hammer = -1;
    for (int i = 2; i < world.count; ++i)
        if (world.objects[static_cast<std::size_t>(i)].category == 5) {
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
            world.objects[0].speed = 0;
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
void pin_ship(games::combat::world& world, int i, int x, int y, int z) {
    auto& s = world.objects[static_cast<std::size_t>(i)];
    s.x = s.previous_x = static_cast<std::int16_t>(x);
    s.y = s.previous_y = static_cast<std::int16_t>(y);
    s.z = s.previous_z = static_cast<std::int16_t>(z);
    s.speed = s.top_speed = 0;
    s.turn_rate = 0;
}

/// Puts the first ship of the fight (a kite) at a place, pinned, and every other ship of it far off
/// at the other end of the field (the fight goes on: an empty one is won), and gives the first
/// one's index.
int kite_at(games::combat::world& world, int x, int y, int z) {
    int first = -1, far_off = 0;
    for (int i = 2; i < world.count; ++i)
        if (world.objects[static_cast<std::size_t>(i)].category == 5) {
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
    ASSERT_TRUE(game.begin());
    const char* const keys[3] = {"key:k", "key:r", "key:f"};
    struct attitude {
        int heading, pitch, roll;
    };
    for (int kind = 0; kind < 3; ++kind)
        for (const attitude a :
             {attitude{0, 0, 0}, attitude{0x2000, 0x0800, 0}, attitude{0xC000, 0xFA00, 0x1000}}) {
            auto* const screen = game.fight(2, 1, 4);
            ASSERT_NE(screen, nullptr);
            auto& world = const_cast<games::combat::world&>(screen->world());
            const int top = std::max<int>(world.objects[0].top_speed, 2);
            for (const int speed : {0, top / 2, top}) {
                // (A homing craft needs something to follow: a ship far off to one side.)
                const int far_off = kite_at(world, 9000, 9000, 0);
                world.objects[0].speed = static_cast<std::int16_t>(speed);
                world.objects[0].heading = static_cast<std::uint16_t>(a.heading);
                world.objects[0].pitch = static_cast<std::uint16_t>(a.pitch);
                world.objects[0].roll = static_cast<std::uint16_t>(a.roll);
                // (The first of each kind goes with the real key, and so is flown; the rest are
                // launched as the key does.)
                int made = -1;
                if (kind == 1 || speed != 0 || a.heading != 0) {
                    made = world.launch_missile(kind, far_off);
                } else {
                    ASSERT_TRUE(press(*game.walk, keys[kind]));
                    for (int i = 2; i < world.count; ++i)
                        if (world.objects[static_cast<std::size_t>(i)].category >= 2 &&
                            world.objects[static_cast<std::size_t>(i)].category <= 4 &&
                            world.objects[static_cast<std::size_t>(i)].owner == 1)
                            made = i;
                }
                ASSERT_GE(made, 2) << "kind " << kind << " speed " << speed;
                // (The tug comes level and straight again, as a pilot does after the launch: the
                // craft's way is then across the tug's.)
                world.objects[0].heading = world.objects[0].pitch = world.objects[0].roll = 0;
                double last =
                    apart(world.objects[static_cast<std::size_t>(made)], world.objects[0]);
                for (int frame = 0; frame < 60; ++frame) {
                    world.objects[0].speed = static_cast<std::int16_t>(speed);
                    game.walk->run_ticks(4);
                    const auto& craft = world.objects[static_cast<std::size_t>(made)];
                    ASSERT_NE(craft.state(), 0)
                        << "kind " << kind << " speed " << speed << " frame " << frame;
                    ASSERT_EQ(craft.owner & 0x80, 0) << "kind " << kind << " speed " << speed
                                                     << " frame " << frame << ": it is blown up";
                    const double now = apart(craft, world.objects[0]);
                    EXPECT_GE(now, last - 1)
                        << "kind " << kind << " speed " << speed << " frame " << frame;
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
void fly_tug(games::combat::world& world, int x, int y, int speed) {
    auto& tug = world.objects[0];
    tug.x = tug.previous_x = static_cast<std::int16_t>(x);
    tug.y = tug.previous_y = static_cast<std::int16_t>(y);
    tug.z = tug.previous_z = 0;
    tug.heading = tug.pitch = tug.roll = 0;
    tug.speed = static_cast<std::int16_t>(speed);
}

/// One frame of the fight with the tug held at `speed` until it meets something.
void run_frame(feel_game& game, games::combat::world& world, int speed, bool held) {
    if (held)
        world.objects[0].speed = static_cast<std::int16_t>(speed);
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
        auto& world = const_cast<games::combat::world&>(screen->world());
        const int kite = kite_at(world, lateral, 3000, 0);
        fly_tug(world, 0, 1800, 36);
        bool bumped = false;
        for (int frame = 0; frame < 700 && world.objects[0].y < 4200; ++frame) {
            run_frame(game, world, 36, !bumped);
            bumped = bumped || world.bumped_by == kite;
        }
        EXPECT_EQ(bumped, expected) << "passing " << lateral << " units to the side";
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_feel, the_tug_rebounds_from_a_ship_it_runs_into_and_does_not_stop_dead) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_rebound");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = const_cast<games::combat::world&>(screen->world());
    // The kite faces the tug and its nose ends 516 units ahead of its middle; the tug's nose is 534
    // ahead of its own.
    const int kite = kite_at(world, 0, 3000, 0);
    fly_tug(world, 0, 1400, 36);
    std::vector<std::array<int, 3>> record; // frame, y, speed
    int bump_frame = -1;
    for (int frame = 0; frame < 400; ++frame) {
        run_frame(game, world, 36, bump_frame < 0);
        record.push_back({frame, world.objects[0].y, world.objects[0].speed});

        if (bump_frame < 0 && world.bumped_by == kite)
            bump_frame = frame;
    }
    ASSERT_GE(bump_frame, 0) << "the tug runs into the kite";
    const int at = record[static_cast<std::size_t>(bump_frame)][1];
    EXPECT_NEAR(at, 3000 - 516 - 534, 130) << "it touches where the two hulls meet";
    // Afterwards it is slower, still moving, and has been thrown back from where it met the kite.
    const int before = record[static_cast<std::size_t>(std::max(0, bump_frame - 1))][2];
    EXPECT_GE(before, 30);
    const auto after = record[static_cast<std::size_t>(bump_frame)][2];
    EXPECT_GT(after, 0) << "not a dead stop";
    EXPECT_LT(after, before);
    int back_most = at;
    for (std::size_t k = static_cast<std::size_t>(bump_frame); k < record.size(); ++k)
        back_most = std::min(back_most, record[k][1]);
    EXPECT_LT(back_most, at - 60) << "it is thrown back from the kite";
    if (std::getenv("EBB_FEEL_REPORT"))
        for (const auto& r : record)
            if (r[0] >= bump_frame - 3 && r[0] <= bump_frame + 24)
                std::fprintf(stderr, "frame %d tug y %d speed %d\n", r[0], r[1], r[2]);
}

TEST(long_ebb_feel, a_hull_that_touches_the_tugs_nose_is_at_its_window) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_eye");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = const_cast<games::combat::world&>(screen->world());
    // The eye is in the wheelhouse at the tug's nose (the cabin's box is the nose's top).
    EXPECT_NEAR(world.eye_offset[1], 468, 40);
    EXPECT_GT(world.eye_offset[2], 90);
    // The kite faces the tug, its nose 516 units ahead of its middle.
    const int kite = kite_at(world, 0, 3000, 0);
    fly_tug(world, 0, 1400, 36);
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
    const auto& tug = world.objects[0];
    const auto& hull = world.objects[static_cast<std::size_t>(kite)];
    const double nose_gap = (hull.y - 516) - (tug.y + world.eye_offset[1]);
    EXPECT_LT(std::fabs(nose_gap), 220) << "units from the eye to the kite's nose at contact";
    EXPECT_LT(std::fabs(nose_gap), (hull.y - 516) - tug.y - 250) << "nearer than from the centre";
    // The view draws it from the eye: the kite is seen that far ahead, not from the centre.
    auto copy = world;
    const auto seen = games::screens::look_from(copy, 0);
    const auto at = std::find_if(seen.begin(), seen.end(),
                                 [kite](const auto& item) { return item.index == kite; });
    ASSERT_NE(at, seen.end());
    EXPECT_NEAR(at->y, hull.y - tug.y - world.eye_offset[1], 4);
    EXPECT_NEAR(at->z, -world.eye_offset[2], 4);
}

TEST(long_ebb_feel, a_bump_costs_in_proportion_to_how_hard_the_ships_met) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_cost");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = const_cast<games::combat::world&>(screen->world());
    const int kite = kite_at(world, 0, 3000, 0);
    world.shield_front = world.shield_back = 0; // (nothing turns a blow aside)
    // With the whole at 150 and halt_damage 64: a closing speed of 30 costs 12, of 90 costs 38.
    std::array<int, 2> cost{};
    int k = 0;
    for (const int closing : {30, 90}) {
        world.bump_rest = 0;
        world.events.clear();
        world.rebound_player(kite, closing);
        for (const auto& e : world.events)
            if (e.what == games::combat::event::kind::player_struck)
                cost[static_cast<std::size_t>(k)] = e.value;
        ++k;
    }
    EXPECT_EQ(cost[0], 12);
    EXPECT_EQ(cost[1], 38);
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
        auto& world = const_cast<games::combat::world&>(screen->world());
        double first = 0;
        for (const int second : {1, 5, 9, 14}) {
            game.walk->run_ticks(static_cast<std::uint64_t>(second == 1 ? 70 : 4 * 70));
            double nearest = 1e9;
            for (int i = 2; i < world.count; ++i)
                if (world.objects[static_cast<std::size_t>(i)].category == 5)
                    nearest = std::min(nearest, apart(world.objects[static_cast<std::size_t>(i)],
                                                      world.objects[0]));
            if (first == 0)
                first = nearest;
            shot(*game.walk, tag + "_" + name + "_" + std::to_string(second) + "s");
            if (second == 1)
                EXPECT_GT(nearest, 4000) << name << " starts a long way off";
        }
        game.run.session->screens().pop();
    }
}
