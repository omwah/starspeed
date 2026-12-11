// The pace of The Long Ebb's fights (`pace_percent` of `rules/fight_world.json`): the one number
// that makes them faster, what it takes and what it leaves, and that nothing passes through
// anything at the highest speeds. The expected numbers follow the pack's pace, so that another one
// may be tried by changing the pack alone.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

struct paced_play {
    explicit paced_play(const char* saves) : run(fresh_dir(saves)) {}
    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* cockpit = nullptr;

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "the game did not come to its cockpit";
        return ::testing::AssertionSuccess();
    }

    /// The pace of the fights made from now on, as the pack's file would give it.
    void set_pace(int percent) {
        const_cast<games::hooks::game_data&>(run.host->data()).fight_world.pace_percent = percent;
    }

    /// The tug with the first part each of its sockets takes (the Wingman's left out).
    void fill_every_socket() {
        auto& tug = *games::common::campaign_view_adapter(*run.game).player_model().declared();
        const int wingman = run.host->data().items->find("wing_mind");
        for (std::size_t bay = 0; bay < tug.bays.size(); ++bay)
            for (std::size_t s = 0; s < tug.bays[bay].size(); ++s) {
                const auto& takes = tug.layout->bays[bay].sockets[s].takes;
                if (takes.empty() || takes.front() == wingman)
                    continue;
                tug.bays[bay][s].part = takes.front();
                tug.bays[bay][s].hit = false;
            }
        tug.refresh();
    }

    ::testing::AssertionResult fight(int species, int level) {
        auto screen = run.game->make_combat(species, level, false);
        cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return ::testing::AssertionFailure() << "no cockpit";
        run.session->screens().push(std::move(screen));
        walk->run_ticks(8);
        return ::testing::AssertionSuccess();
    }

    void leave() {
        run.session->screens().pop();
        cockpit = nullptr;
    }

    games::combat::wide::wide_world& world() { return wide_world_of(*cockpit); }
};

/// The ships of the fleet.
std::vector<int> fleet_of(const games::combat::wide::wide_world& w) {
    std::vector<int> ships;
    for (int i = 2; i < w.count; ++i)
        if (w.bodies[static_cast<std::size_t>(i)].category == 5 &&
            w.bodies[static_cast<std::size_t>(i)].owner >= 2)
            ships.push_back(i);
    return ships;
}

/// Puts every ship of the fleet far off and standing, with no engines and no turn.
void send_away(games::combat::wide::wide_world& w, const std::vector<int>& ships) {
    for (std::size_t k = 0; k < ships.size(); ++k) {
        auto& b = w.bodies[static_cast<std::size_t>(ships[k])];
        put_body(w, ships[k], 900000 + 20000 * static_cast<int>(k), 900000, 0);
        b.speed = b.want_speed = b.accel = b.turn_rate = 0;
        b.thrust_flight = false;
    }
}

} // namespace

TEST(long_ebb_pace, a_pace_of_a_hundred_changes_nothing_and_another_takes_speeds_and_distances) {
    SKIP_WITHOUT_LARGE_FILES();
    paced_play game("starspeed_long_ebb_pace_numbers");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    ASSERT_FALSE(data.fight_shape.launch_types.empty());

    auto numbers = data.fight_numbers;
    auto world = data.fight_world;
    auto shape = data.fight_shape;
    // (The pace alone: the ships' percent, which the game ships at 1150, has its own tests in
    // `long_ebb_speed_test.cpp` and is taken out here, as the pace's own tests are of the pace.)
    world.ship_speed_percent = 100;
    world.pace_percent = 100;
    const auto same_world = world;
    games::combat::apply_pace(numbers, world, shape);
    EXPECT_EQ(numbers, data.fight_numbers);
    EXPECT_EQ(world, same_world);
    for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
        EXPECT_EQ(shape.launch_types[k].speed, data.fight_shape.launch_types[k].speed);
        EXPECT_EQ(shape.launch_types[k].top_speed, data.fight_shape.launch_types[k].top_speed);
        EXPECT_EQ(shape.launch_types[k].accel, data.fight_shape.launch_types[k].accel);
    }

    world.pace_percent = 300;
    games::combat::apply_pace(numbers, world, shape);
    const auto& n = data.fight_numbers;
    const auto& w = data.fight_world;
    EXPECT_EQ(numbers.gun_speed, 3 * n.gun_speed);
    EXPECT_EQ(numbers.bolt_speed, 3 * n.bolt_speed);
    EXPECT_EQ(numbers.bolt_range, 3 * n.bolt_range);
    EXPECT_EQ(numbers.come_home_distance, 3 * n.come_home_distance);
    EXPECT_EQ(numbers.gun_life_ticks, n.gun_life_ticks);
    EXPECT_EQ(numbers.cannon_damage, n.cannon_damage);
    EXPECT_EQ(world.player_speed_percent, 3 * w.player_speed_percent);
    EXPECT_EQ(world.thrust_accel, 3 * w.thrust_accel);
    EXPECT_EQ(world.thruster_sway, 3 * w.thruster_sway);
    EXPECT_EQ(world.wingman_speed, 3 * w.wingman_speed);
    EXPECT_EQ(world.damage_ref_speed, w.damage_ref_speed);
    EXPECT_EQ(world.damage_floor_speed, w.damage_floor_speed);
    EXPECT_EQ(world.hold_torque, w.hold_torque);
    for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
        const auto& from = data.fight_shape.launch_types[k];
        EXPECT_EQ(shape.launch_types[k].speed, 3 * from.speed);
        EXPECT_EQ(shape.launch_types[k].top_speed, 3 * from.top_speed);
        EXPECT_EQ(shape.launch_types[k].accel, 3 * from.accel);
        EXPECT_EQ(shape.launch_types[k].turn_rate, from.turn_rate);
    }
}

TEST(long_ebb_pace, the_tug_the_fleets_and_the_craft_fly_at_the_packs_pace) {
    SKIP_WITHOUT_LARGE_FILES();
    paced_play game("starspeed_long_ebb_pace_flown");
    ASSERT_TRUE(game.begin());
    const int pace = game.run.host->data().fight_world.pace_percent;
    ASSERT_TRUE(game.fight(4, 0));
    auto& w = game.world();
    // A new tug's two cell stacks are 1,034 at a pace of 100 (90 before the ships' percent) and a
    // skiff 6,612 (575): the file's speed at the ships' percent, and then at the pace.
    EXPECT_EQ(w.bodies[0].top_speed, tug_top_speed(72, pace));
    const auto ships = fleet_of(w);
    ASSERT_EQ(ships.size(), 2u);
    for (const int i : ships)
        EXPECT_EQ(w.bodies[static_cast<std::size_t>(i)].top_speed,
                  at_the_ships_speed(575) * pace / 100);
    EXPECT_EQ(w.env().numbers.gun_speed,
              game.run.host->data().fight_numbers.gun_speed * pace / 100);
    // A gnat's speed is past a byte at any pace above 100.
    const int gnat = w.launch_missile(1, ships.front());
    ASSERT_GE(gnat, 2);
    EXPECT_EQ(w.bodies[static_cast<std::size_t>(gnat)].speed,
              at_the_ships_speed(game.run.host->data().fight_shape.launch_types[1].speed) * pace /
                  100);
    game.leave();
}

TEST(long_ebb_pace, a_full_tug_and_a_ship_closing_head_on_meet_at_a_pace_of_three_hundred) {
    SKIP_WITHOUT_LARGE_FILES();
    paced_play game("starspeed_long_ebb_pace_head_on");
    ASSERT_TRUE(game.begin());
    game.set_pace(300);
    game.fill_every_socket();
    // The kites, the hammer with its sparks, and the skiffs: one ship of each kind.
    const struct {
        int species, level, ship, top;
    } kinds[] = {{2, 0, 0, 0}, {3, 1, 0, 360}, {3, 1, 1, 675}, {4, 0, 0, 1725}};
    for (const auto& kind : kinds) {
        // (Off the middle too: the hulls meet by a side.)
        for (const int aside : {0, 150, -150}) {
            SCOPED_TRACE(std::to_string(kind.species) + " ship " + std::to_string(kind.ship) +
                         " aside " + std::to_string(aside));
            ASSERT_TRUE(game.fight(kind.species, kind.level));
            auto& w = game.world();
            const auto ships = fleet_of(w);
            ASSERT_GT(static_cast<int>(ships.size()), kind.ship);
            send_away(w, ships);
            game.walk->run_ticks(12);
            const int top = w.bodies[0].top_speed;
            ASSERT_GT(top, 600);
            const int other = ships[static_cast<std::size_t>(kind.ship)];
            put_body(w, 0, 0, 0, 0);
            turn_body(w, 0, 0, 0, 0);
            w.bodies[0].speed = w.bodies[0].want_speed = top;
            put_body(w, other, aside, 9000, 0);
            turn_body(w, other, 0x8000, 0, 0);
            auto& b = w.bodies[static_cast<std::size_t>(other)];
            b.speed = b.top_speed = b.want_speed = kind.top;
            ASSERT_TRUE(press(*game.walk, "key:+"));
            const auto before = w.bumps;
            for (int frame = 0; frame < 300 && w.bumps == before; ++frame) {
                game.walk->run_ticks(4);
                ASSERT_LT(w.bodies[0].at.y, w.bodies[static_cast<std::size_t>(other)].at.y)
                    << "the two went past each other without meeting";
            }
            EXPECT_GT(w.bumps, before);
            EXPECT_EQ(w.bumped_by, other);
            game.leave();
        }
    }
}

TEST(long_ebb_pace, the_speed_meter_and_the_flight_path_marker_read_at_the_fights_pace) {
    SKIP_WITHOUT_LARGE_FILES();
    paced_play game("starspeed_long_ebb_pace_meter");
    ASSERT_TRUE(game.begin());
    const int pace = game.run.host->data().fight_world.pace_percent;
    ASSERT_TRUE(game.fight(2, 0));
    auto& w = game.world();
    send_away(w, fleet_of(w));
    // (The line of the arrival goes, and the bay's doors are open.)
    game.walk->run_ticks(600);
    // A velocity of `ahead` and `right` speed units, read before the engines have a frame at it.
    const auto going = [&](int ahead, int right) {
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        w.bodies[0].speed = 0;
        w.bodies[0].drift = {right * 32, ahead * 32, 0};
    };
    // The meter reads in the engines' power, so a new tug's top speed (1,034 at a pace of 100, 90
    // before the ships' percent) is 72 on it whatever the pace, and so is its mark for the part
    // along the nose.
    const int top = tug_top_speed(72, pace);
    going(top, 0);
    auto read = game.cockpit->instruments().true_speed;
    ASSERT_TRUE(read);
    EXPECT_EQ(read->speed, 72);
    EXPECT_EQ(read->ahead, 72);
    going(0, top);
    read = game.cockpit->instruments().true_speed;
    ASSERT_TRUE(read);
    EXPECT_EQ(read->speed, 72);
    EXPECT_EQ(read->ahead, 0);
    // The marker is hidden under a speed of 4 at a pace of 100.
    going(4 * pace / 100 - 1, 0);
    EXPECT_FALSE(game.cockpit->flight_path_now());
    going(4 * pace / 100, 0);
    EXPECT_TRUE(game.cockpit->flight_path_now());
    // The throttle's pointer is on the same scale: full is at the top speed's place. A step of the
    // keys is 10 speed units a pace of 100 whatever the ships' percent (it was a ninth of a top of
    // 90 and is a hundredth of 1,034): the pointer moves from 72 to 71 by it.
    ASSERT_TRUE(press(*game.walk, "key:+"));
    ASSERT_TRUE(game.cockpit->instruments().throttle);
    EXPECT_EQ(game.cockpit->instruments().throttle->at, 72);
    ASSERT_TRUE(press(*game.walk, "key:_"));
    const int step = 10 * pace / 100;
    EXPECT_EQ(game.cockpit->instruments().throttle->at,
              static_cast<int>(std::lround(72.0 * (top - step) / top)));
    game.leave();
}
