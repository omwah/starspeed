// How `ship_speed_percent` works on The Long Ebb's fights: at 100 it changes nothing, and above it
// every ship and craft flies faster while no shot, and no turn, does.
#include "games/common/combat/fight_numbers.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/combat/fight_sim.h"
#include "games/common/combat/fight_world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/combat/wide_world.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <entt/entt.hpp>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace wide = games::combat::wide;
using fight_world = games::combat::fight_world;

} // namespace

TEST(long_ebb_speed, the_game_ships_at_100_and_100_changes_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto rules = json_of("rules/fight_world.json");
    ASSERT_TRUE(rules.contains("ship_speed_percent"));
    EXPECT_EQ(fight_world{}.ship_speed_percent, 100) << "an engine default changes nothing";
    // At 100 (with a pace of 100) nothing is changed: the numbers, the world's and the craft's are
    // byte for byte as the pack gave them.
    static_assert(std::is_trivially_copyable_v<fight_world>);
    play game("starspeed_long_ebb_speed_numbers");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    ASSERT_FALSE(data.fight_shape.launch_types.empty());
    EXPECT_EQ(data.fight_world.ship_speed_percent, 100);
    auto numbers = data.fight_numbers;
    auto world = data.fight_world;
    auto shape = data.fight_shape;
    world.pace_percent = 100;
    const auto given = world;
    games::combat::apply_pace(numbers, world, shape);
    EXPECT_EQ(numbers, data.fight_numbers);
    EXPECT_EQ(std::memcmp(&world, &given, sizeof(fight_world)), 0);
    for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
        const auto& at = shape.launch_types[k];
        const auto& was = data.fight_shape.launch_types[k];
        EXPECT_EQ(at.speed, was.speed);
        EXPECT_EQ(at.top_speed, was.top_speed);
        EXPECT_EQ(at.accel, was.accel);
    }
    // At the pack's pace and 100 the craft are at the pace alone.
    world = data.fight_world;
    shape = data.fight_shape;
    games::combat::apply_pace(numbers, world, shape);
    const int pace = data.fight_world.pace_percent;
    for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
        const auto& was = data.fight_shape.launch_types[k];
        EXPECT_EQ(shape.launch_types[k].speed, was.speed * pace / 100);
        EXPECT_EQ(shape.launch_types[k].top_speed, was.top_speed * pace / 100);
        EXPECT_EQ(shape.launch_types[k].accel, was.accel * pace / 100);
    }
}

TEST(long_ebb_speed, the_percent_takes_the_ships_speeds_and_thrust_and_no_shot_and_no_turn) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_speed_apply");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    for (const int pace : {100, 200}) {
        games::combat::fight_numbers numbers = data.fight_numbers;
        auto shape = data.fight_shape;
        auto world = data.fight_world;
        world.pace_percent = pace;
        // (What the pace alone makes of them.)
        auto paced_numbers = numbers;
        auto paced_shape = data.fight_shape;
        auto paced = world;
        paced.ship_speed_percent = 100;
        games::combat::apply_pace(paced_numbers, paced, paced_shape);
        auto fast_numbers = numbers;
        auto fast = world;
        fast.ship_speed_percent = 400;
        games::combat::apply_pace(fast_numbers, fast, shape);
        // Every speed of a ship, and what takes it there and back, by the percent...
        EXPECT_EQ(fast.player_speed_percent, 4 * paced.player_speed_percent);
        EXPECT_EQ(fast.thrust_accel, 4 * paced.thrust_accel);
        EXPECT_EQ(fast.throttle_catch_up, 4 * paced.throttle_catch_up);
        EXPECT_EQ(fast.recall_speed, 4 * paced.recall_speed);
        EXPECT_EQ(fast.wingman_speed, 4 * paced.wingman_speed);
        EXPECT_EQ(fast.wingman_tug_speed, 4 * paced.wingman_tug_speed);
        EXPECT_GT(paced.wingman_speed, 0);
        EXPECT_GT(paced.wingman_tug_speed, 0);
        for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
            const auto& at = shape.launch_types[k];
            const auto& was = paced_shape.launch_types[k];
            EXPECT_EQ(at.speed, 4 * was.speed) << k;
            EXPECT_EQ(at.top_speed, 4 * was.top_speed) << k;
            EXPECT_EQ(at.accel, 4 * was.accel) << k;
            // ...and not a craft's turn, its mass or what it does.
            EXPECT_EQ(at.turn_rate, was.turn_rate) << k;
            EXPECT_EQ(at.turn_gain, was.turn_gain) << k;
            EXPECT_EQ(at.steer_after, was.steer_after) << k;
            EXPECT_EQ(at.eject_speed, was.eject_speed) << k;
            EXPECT_EQ(at.missile_mass, was.missile_mass) << k;
            EXPECT_EQ(at.damage, was.damage) << k;
        }
        EXPECT_EQ(fast.ship_speed_percent, 400) << "the number itself is left as it is";
        // None of the shots, the probe, the sights, the leash or the turns.
        EXPECT_EQ(fast_numbers, paced_numbers) << "at a pace of " << pace;
        // Nothing else of the world's: with the six numbers put back, the world is the paced one.
        fast.ship_speed_percent = paced.ship_speed_percent;
        for (const auto member : {&fight_world::player_speed_percent, &fight_world::thrust_accel,
                                  &fight_world::throttle_catch_up, &fight_world::recall_speed,
                                  &fight_world::wingman_speed, &fight_world::wingman_tug_speed})
            fast.*member = paced.*member;
        EXPECT_EQ(std::memcmp(&fast, &paced, sizeof(fight_world)), 0)
            << "nothing else is scaled, at a pace of " << pace;
    }
}

TEST(long_ebb_speed, a_craft_cut_at_the_fastest_speed_takes_its_acceleration_down_with_it) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_speed_cut");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    auto numbers = data.fight_numbers;
    auto shape = data.fight_shape;
    auto world = data.fight_world;
    world.pace_percent = 200;
    world.ship_speed_percent = 5000;
    games::combat::apply_pace(numbers, world, shape);
    const auto& was = data.fight_shape.launch_types;
    for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
        const long long top = was[k].top_speed * 50LL * 2;
        const long long accel = was[k].accel * 50LL * 2;
        const auto& at = shape.launch_types[k];
        EXPECT_LE(at.speed, 32767) << k;
        EXPECT_EQ(at.top_speed, std::min<long long>(top, 32767)) << k;
        EXPECT_EQ(at.accel, top > 32767 ? accel * 32767 / top : accel) << k;
    }
    // The gnat (the second) is the one that is cut: 900 at 50 times and a pace of 200.
    ASSERT_GT(was[1].top_speed * 100, 32767);
    EXPECT_EQ(shape.launch_types[1].top_speed, 32767);
    EXPECT_EQ(shape.launch_types[1].accel, 40 * 100 * 32767 / (900 * 100));
}

namespace {

/// What a fight of the shipped game holds at a ships' percent: the tug's top speed and thrust, each
/// ship of the fleet's top speed and acceleration, the launched craft's numbers as the fight has
/// them, and the speed of the bolts the fleet fires.
struct fleet_reading {
    int tug_top = 0, tug_thrust = 0, catch_up = 0, gun_speed = 0, bolt_speed = 0;
    std::vector<std::array<int, 3>> ships; ///< top speed, acceleration, turn rate
    std::vector<std::array<int, 4>> craft; ///< speed, top speed, acceleration, turn rate
    std::vector<int> bolts;                ///< the speeds of the fleet's bolts
};

/// A fight of the species at `level`, flown with the ships' percent at `percent`, for as long as
/// it takes the fleet to fire `bolts_wanted` bolts.
fleet_reading read_fleet(const char* saves, int percent, int species, int level, int bolts_wanted) {
    fleet_reading out;
    play game(saves);
    game.run.change_fight_world = [percent](fight_world& w) { w.ship_speed_percent = percent; };
    EXPECT_TRUE(game.begin());
    auto screen = game.run.game->make_combat(species, level, false);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    EXPECT_NE(cockpit, nullptr);
    if (!cockpit)
        return out;
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(8);
    auto& w = wide_world_of(*cockpit);
    out.tug_top = w.bodies[0].top_speed;
    out.tug_thrust = w.thrust_of_player();
    out.catch_up = w.numbers().throttle_catch_up;
    out.gun_speed = w.env().numbers.gun_speed;
    out.bolt_speed = w.env().numbers.bolt_speed;
    for (int i = 2; i < w.count; ++i) {
        const auto& b = w.bodies[static_cast<std::size_t>(i)];
        if (b.category == 5 && b.owner >= 2)
            out.ships.push_back({b.top_speed, b.accel, b.turn_rate});
    }
    const auto& weapons = *w.env().weapons;
    for (std::size_t k = 0; k < 3; ++k)
        out.craft.push_back(
            {weapons.speed[k], weapons.top_speed[k], weapons.accel[k], weapons.turn_rate[k]});
    // The fleet's bolts are the bodies of category 1 that belong to a species and were not there
    // a tick before.
    std::vector<bool> known(static_cast<std::size_t>(w.count), true);
    for (int tick = 0; tick < 4000 && static_cast<int>(out.bolts.size()) < bolts_wanted; ++tick) {
        game.walk->run_ticks(1);
        known.resize(static_cast<std::size_t>(w.count), false);
        for (int i = 2; i < w.count; ++i) {
            const auto& b = w.bodies[static_cast<std::size_t>(i)];
            const bool bolt = b.category == 1 && b.owner >= 2 && b.owner < 0x80;
            if (bolt && !known[static_cast<std::size_t>(i)])
                out.bolts.push_back(b.speed);
            known[static_cast<std::size_t>(i)] = bolt;
        }
    }
    game.run.session->screens().pop();
    return out;
}

} // namespace

TEST(long_ebb_speed, every_class_of_ship_flies_at_the_percent_and_no_shot_or_turn_does) {
    SKIP_WITHOUT_LARGE_FILES();
    const int pace = json_of("rules/fight_world.json").at("pace_percent");
    const int times = 4;
    // The kites, the hammer with its sparks, and the skiffs (the kites fire nothing).
    for (const auto& [species, level, bolts] :
         {std::tuple{2, 0, 0}, std::tuple{3, 1, 1}, std::tuple{4, 1, 1}}) {
        SCOPED_TRACE("species " + std::to_string(species));
        const auto base =
            read_fleet("starspeed_long_ebb_speed_fleet_base", 100, species, level, bolts);
        const auto fast =
            read_fleet("starspeed_long_ebb_speed_fleet_fast", 100 * times, species, level, bolts);
        // The tug's top speed, thrust and retro catch-up...
        EXPECT_GT(base.tug_top, 0);
        EXPECT_EQ(fast.tug_top, times * base.tug_top);
        EXPECT_EQ(fast.tug_thrust, times * base.tug_thrust);
        EXPECT_EQ(fast.catch_up, times * base.catch_up);
        // ...each ship of the fleet's top speed and acceleration, not its turn...
        ASSERT_FALSE(base.ships.empty());
        ASSERT_EQ(fast.ships.size(), base.ships.size());
        for (std::size_t k = 0; k < base.ships.size(); ++k) {
            EXPECT_EQ(fast.ships[k][0], times * base.ships[k][0]) << "ship " << k;
            EXPECT_EQ(fast.ships[k][1], times * base.ships[k][1]) << "ship " << k;
            EXPECT_EQ(fast.ships[k][2], base.ships[k][2]) << "ship " << k;
        }
        // ...and each craft's speed, top speed and acceleration, not its turn.
        ASSERT_EQ(base.craft.size(), 3u);
        ASSERT_EQ(fast.craft.size(), 3u);
        for (std::size_t k = 0; k < 3; ++k) {
            for (std::size_t n = 0; n < 3; ++n)
                EXPECT_EQ(fast.craft[k][n], times * base.craft[k][n]) << "craft " << k << "/" << n;
            EXPECT_EQ(fast.craft[k][3], base.craft[k][3]) << "craft " << k;
        }
        // The guns' and the fleet's bolts fly as fast as they did.
        EXPECT_EQ(fast.gun_speed, base.gun_speed);
        EXPECT_EQ(fast.bolt_speed, base.bolt_speed);
        if (bolts > 0) {
            ASSERT_FALSE(base.bolts.empty()) << "the fleet fired no bolt";
            ASSERT_FALSE(fast.bolts.empty()) << "the fleet fired no bolt at the percent";
            EXPECT_EQ(fast.bolts.front(), base.bolts.front());
            EXPECT_EQ(base.bolts.front(), 1000 * pace / 100);
        }
    }
}

TEST(long_ebb_speed, a_fleet_ship_cut_at_the_fastest_speed_takes_its_acceleration_down_with_it) {
    SKIP_WITHOUT_LARGE_FILES();
    // 5000 percent: a skiff's 575 is 57,500 at a pace of 200, past what a ship's top speed may be.
    const int pace = json_of("rules/fight_world.json").at("pace_percent");
    const auto fast = read_fleet("starspeed_long_ebb_speed_fleet_cut", 5000, 4, 1, 0);
    ASSERT_FALSE(fast.ships.empty());
    const long long top = 575LL * 50 * pace / 100;
    const long long accel = 14LL * 50 * pace / 100;
    ASSERT_GT(top, 32767);
    for (const auto& ship : fast.ships) {
        EXPECT_EQ(ship[0], 32767);
        EXPECT_EQ(ship[1], accel * 32767 / top);
    }
}

namespace {

/// How many ships of `species` the fight's table holds.
int ships_in_the_table(const games::screens::combat_screen& cockpit, int species) {
    int found = 0;
    for (int i = 2; i < cockpit.sim().count(); ++i)
        found += cockpit.sim().at(i).category == 5 && cockpit.sim().at(i).owner == species;
    return found;
}

/// A new game's fight against `species` at `level` at the fast setting of the ships' speed, on top
/// of the session and a second old.
struct fast_fight {
    explicit fast_fight(const char* saves) : game(saves) { at_the_fast_ship_speed(game.run); }

    ::testing::AssertionResult open(int species, int level) {
        if (auto ok = game.begin(); !ok)
            return ok;
        if (game.run.host->data().fight_world.ship_speed_percent != fast_ship_speed)
            return ::testing::AssertionFailure() << "the game is not at the fast speed";
        auto screen = game.run.game->make_combat(species, level, false);
        cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return ::testing::AssertionFailure() << "the fight is not a cockpit";
        watching = cockpit->watch();
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(70);
        return ::testing::AssertionSuccess();
    }

    play game;
    games::screens::combat_screen* cockpit = nullptr;
    std::weak_ptr<games::screens::combat_screen* const> watching;
};

/// A fleet's fight at the fast speed is started, with its ships in the table, won (the fleet is
/// taken out of the fight and the fight ends as won), and lost (the tug's hull is gone and she
/// breaks up).
void smoke(const char* saves, int species, int level, int ships) {
    {
        fast_fight fight((std::string(saves) + "_won").c_str());
        ASSERT_TRUE(fight.open(species, level));
        ASSERT_EQ(ships_in_the_table(*fight.cockpit, species), ships)
            << "the fleet is in the fight";
        EXPECT_EQ(fight.cockpit->sim().status().phase, 2) << "and the fight is on";
        auto& world = wide_world_of(*fight.cockpit);
        for (int i = world.count - 1; i >= 2; --i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
                world.bodies[static_cast<std::size_t>(i)].owner == species)
                world.remove(i);
        bool won = false;
        for (int t = 0; t < 600 && !won && !fight.watching.expired(); ++t) {
            fight.game.walk->run_ticks(1);
            won = !fight.watching.expired() && fight.cockpit->won();
        }
        EXPECT_TRUE(won || fight.watching.expired()) << "the fight is won";
    }
    {
        fast_fight fight((std::string(saves) + "_lost").c_str());
        ASSERT_TRUE(fight.open(species, level));
        const_cast<games::combat::declared_ship&>(*fight.cockpit->ship_model().declared()).hull = 0;
        fight.game.walk->run_ticks(8);
        EXPECT_TRUE(fight.cockpit->exploding()) << "the tug breaks up";
        // (She is taken off before she ends the game.)
        fight.game.run.session->screens().pop();
    }
}

} // namespace

// Smoke tests of the fights at the fast setting: each fleet is in its fight, which can be won and
// lost. How long they take and what they cost is not asked here: the fights are not rebalanced
// for the fast setting (which is why the game ships at 100), and the pilot of the pacing tests
// does not bring the hammers' or the skiffs' fight to an end in three minutes at it (the kites'
// it does: see the test after).
TEST(long_ebb_speed, the_kites_fight_is_started_won_and_lost_at_the_fast_speed) {
    SKIP_WITHOUT_LARGE_FILES();
    smoke("starspeed_long_ebb_speed_fight_kites", 2, 1, 2);
}

TEST(long_ebb_speed, the_hammers_fight_is_started_won_and_lost_at_the_fast_speed) {
    SKIP_WITHOUT_LARGE_FILES();
    smoke("starspeed_long_ebb_speed_fight_hammers", 3, 1, 3);
}

TEST(long_ebb_speed, the_skiffs_fight_is_started_won_and_lost_at_the_fast_speed) {
    SKIP_WITHOUT_LARGE_FILES();
    smoke("starspeed_long_ebb_speed_fight_skiffs", 4, 1, 3);
}
