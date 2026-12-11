// How the tug of The Long Ebb flies by thrust: with the flight assist on (as a fight starts) the
// throttle is a speed and the engines spool up to it over a few frames and come down from it as
// gently as the pack's catch-up gives; with the assist off the throttle is a thrust setting and the
// tug coasts, turned or not, until it is turned against its velocity and burns. The assist key says
// so in the pack's words. EBB_THRUST_REPORT=1 prints the numbers the pack's thrust gives.
#include "audio/cue_map.h"
#include "audio/sound_driver.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/wide/wide_world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using wide_world = games::combat::wide::wide_world;

/// A new game's fight against `species` at `level`, with the fleet taken far off and held still.
struct thrust_game {
    thrust_game() : run(fresh_dir("starspeed_long_ebb_thrust")) {}

    bool open(int species, int level, bool approach = false) {
        if (!run.start())
            return false;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            walk->screen_name() != "talk" || !leave_the_first_talk(*walk, *run.session, *run.game))
            return false;
        auto screen = run.game->make_combat(species, level, approach);
        cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return false;
        run.session->screens().push(std::move(screen));
        walk->run_ticks(4);
        auto& w = world();
        int apart = 0;
        for (int i = 2; i < w.count; ++i)
            if (w.bodies[static_cast<std::size_t>(i)].category == 5) {
                put_body(w, i, 90000 + 1000 * apart++, 90000, 0);
                auto& b = w.bodies[static_cast<std::size_t>(i)];
                b.speed = b.top_speed = b.want_speed = b.accel = b.turn_rate = 0;
            }
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        w.bodies[0].speed = 0;
        return true;
    }

    wide_world& world() { return wide_world_of(*cockpit); }

    /// The tug's velocity, fine units a frame, and its length.
    std::array<double, 3> velocity() {
        const auto& b = world().bodies[0];
        const double sp = b.speed * 32.0;
        const auto& f = b.facing;
        const double one = 1073741824.0;
        return {sp * f[1] / one + b.drift.x, sp * f[4] / one + b.drift.y,
                sp * f[7] / one + b.drift.z};
    }
    double pace() {
        const auto v = velocity();
        return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    }

    /// Presses `key_name` with an Alt held.
    void with_alt(const char* key_name) {
        walk->feed(key("key:left_alt", true));
        walk->run_ticks(1);
        press(*walk, key_name);
        walk->feed(key("key:left_alt", false));
        walk->run_ticks(2);
    }

    /// A frame of the fight.
    void frame() { walk->run_ticks(4); }

    /// The tug as the fight holds it.
    games::combat::ship_model& tug() {
        return const_cast<games::combat::ship_model&>(cockpit->ship_model());
    }
    /// A power cell of the tug lost (its power goes down by a cell's share).
    void lose_a_cell() {
        auto& declared = *tug().declared();
        declared.bays[3][0].part = -1;
        declared.refresh();
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* cockpit = nullptr;
};

} // namespace

TEST(long_ebb_thrust, the_pack_gives_the_tug_its_thrusters_their_momentum_and_a_gentle_throttle) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.open(2, 1));
    const auto& n = game.world().numbers();
    EXPECT_EQ(n.thruster_sway, 12288);
    EXPECT_EQ(n.thruster_heave, 12288);
    EXPECT_EQ(n.thruster_surge, 12288);
    EXPECT_EQ(n.thruster_roll, 160);
    EXPECT_EQ(n.thruster_top, 20);
    EXPECT_EQ(n.thruster_ramp, 6);
    EXPECT_EQ(n.thruster_settle, 80);
    // (The catch-up of the file, 32, taken by the ships' percent: 368; the thrust is 736.)
    EXPECT_EQ(n.throttle_catch_up, at_the_ships_speed(32));
    EXPECT_EQ(n.throttle_catch_up, 368);
    EXPECT_EQ(n.throttle_spool, 6);
    // The catch-up is gentler than the thrust, and the roll stronger than the hold that stops it.
    EXPECT_LT(n.throttle_catch_up, n.thrust_accel);
    EXPECT_GT(n.thruster_roll, n.hold_torque);
}

TEST(long_ebb_thrust, the_pack_gives_the_tug_thrust_scaled_by_its_power_cells) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    const auto& numbers = game.world().numbers();
    EXPECT_GT(numbers.thrust_accel, 0);
    EXPECT_GT(numbers.thrust_power_ref, 0);
    EXPECT_EQ(numbers.reverse_fraction, 0);
    const int top = game.world().bodies[0].top_speed;
    ASSERT_GT(top, 0);
    const int full = numbers.thrust_power_ref * numbers.player_speed_percent / 100;
    EXPECT_EQ(game.world().thrust_of_player(), numbers.thrust_accel * std::min(top, full) / full);
}

TEST(long_ebb_thrust, the_tug_is_a_quarter_faster_than_its_power_and_slow_to_get_there) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    at_a_pace_of_100(game.run);
    ASSERT_TRUE(game.open(2, 1));
    const auto& n = game.world().numbers();
    // The file has the tug a quarter faster than its power and a thrust of 64; the game's ships'
    // percent takes both to 11.5 times: 1,437 percent and a thrust of 736.
    const auto& rules = game.run.host->data().fight_world;
    EXPECT_EQ(rules.player_speed_percent, 125);
    EXPECT_EQ(rules.thrust_accel, 64);
    EXPECT_EQ(n.player_speed_percent, 1437);
    EXPECT_EQ(n.thrust_accel, 736);
    // Three cells (a power of 72): 72 * 1,437 / 100 = 1,034 (it was 90), with the whole of the
    // thrust.
    const int top = 1034;
    EXPECT_EQ(tug_top_speed(72), top);
    EXPECT_EQ(game.world().bodies[0].top_speed, top);
    EXPECT_EQ(game.world().thrust_of_player(), 736);
    // From rest to the top: about 48 frames, 3.2 seconds at 15 frames a second, as at the old
    // speed (the thrust grew with the top speed; it was 26 frames, 1.7 seconds, to a top of 72).
    ASSERT_TRUE(press(*game.walk, "key:+"));
    int up = 0;
    while (game.pace() < top * 32 - 1 && up < 200) {
        game.frame();
        ++up;
    }
    EXPECT_NEAR(up * 6 / 7, 48, 3);
}

TEST(
    long_ebb_thrust,
    with_the_assist_on_the_tug_spools_up_to_its_speed_and_stops_gently_in_the_frames_the_pack_gives) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    const int top = game.world().bodies[0].top_speed;
    // The thrust takes the tug to its speed in `top * 32 / thrust` frames (a speed of 1 is 32 fine
    // units). (The game's clock misses one tick in seven, so a run of four ticks is six sevenths
    // of a frame, counted below.)
    const int thrust = game.world().thrust_of_player();
    ASSERT_GT(thrust, 0);
    const int thrust_frames = (top * 32 + thrust - 1) / thrust;
    ASSERT_TRUE(press(*game.walk, "key:+"));
    int up = 0;
    while (game.pace() < top * 32 - 1 && up < 200) {
        game.frame();
        ++up;
    }
    up = up * 6 / 7;
    const auto& numbers = game.world().numbers();
    ASSERT_GT(numbers.throttle_spool, 0);
    ASSERT_GT(numbers.throttle_catch_up, 0);
    // (The spool-up starts the thrust at a share of it, and adds about half its frames.)
    EXPECT_NEAR(up, thrust_frames + numbers.throttle_spool / 2, 3) << "frames to full speed";
    // The throttle shut at once (Shift with the down key is a stop).
    game.walk->feed(key("key:left_shift", true));
    ASSERT_TRUE(press(*game.walk, "key:_"));
    game.walk->feed(key("key:left_shift", false));
    ASSERT_EQ(game.cockpit->throttle(), 0);
    int down = 0;
    while (game.pace() > 0 && down < 400) {
        game.frame();
        ++down;
    }
    down = down * 6 / 7;
    // The retro thrusters catch up at `throttle_catch_up` fine units of speed a frame: the tug
    // keeps its momentum and comes to rest, without the thrust's sudden stop.
    EXPECT_NEAR(down, top * 32 / numbers.throttle_catch_up, 3) << "frames to stop from full speed";
    EXPECT_GT(down, thrust_frames);
    if (std::getenv("EBB_THRUST_REPORT"))
        std::fprintf(stderr, "THRUST top %d: up %d frames, stop %d frames\n", top, up, down);
}

TEST(long_ebb_thrust, with_the_assist_off_the_tug_coasts_through_a_turn_and_stays_at_its_speed) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    const int top = game.world().bodies[0].top_speed;
    ASSERT_TRUE(press(*game.walk, "key:+"));
    while (game.pace() < top * 32 - 1)
        game.frame();
    game.with_alt("key:b");
    // The throttle shut: with the assist off nothing brakes the tug.
    game.walk->feed(key("key:left_shift", true));
    ASSERT_TRUE(press(*game.walk, "key:_"));
    game.walk->feed(key("key:left_shift", false));
    const auto before = game.velocity();
    for (int f = 0; f < 120; ++f) {
        // (A turn: the nose comes round, the velocity does not.)
        game.walk->feed(key("key:right", true));
        game.frame();
    }
    game.walk->feed(key("key:right", false));
    const auto after = game.velocity();
    EXPECT_NEAR(game.pace(), std::hypot(before[0], std::hypot(before[1], before[2])), 40);
    // (The speed along the nose now is not the speed it was going: the nose has turned.)
    EXPECT_NEAR(after[1], before[1], 80);
    EXPECT_NEAR(after[0], before[0], 80);
    // With the assist on again the tug is brought round by the engines, at their pace.
    game.with_alt("key:b");
    for (int f = 0; f < 3; ++f)
        game.frame();
    const double gap = std::hypot(game.velocity()[0] - after[0], game.velocity()[1] - after[1]);
    EXPECT_GT(gap, 0) << "the assist is pushing";
    EXPECT_LE(gap, 4 * game.world().thrust_of_player() + 1) << "by no more than the thrust";
}

TEST(long_ebb_thrust, the_assist_key_says_so_in_the_packs_words) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    game.with_alt("key:b");
    EXPECT_EQ(game.cockpit->banner(), "Flight assist off. Coasting.");
    game.with_alt("key:b");
    EXPECT_EQ(game.cockpit->banner(), "Flight assist on.");
}

TEST(long_ebb_thrust, a_ram_at_full_speed_slows_the_tug_and_the_engines_take_it_up_again) {
    SKIP_WITHOUT_LARGE_FILES();
    const bool report = std::getenv("EBB_THRUST_REPORT") != nullptr;
    for (const bool assist : {true, false}) {
        thrust_game game;
        at_a_pace_of_100(game.run);
        ASSERT_TRUE(game.open(2, 1));
        auto& w = game.world();
        int kite = -1;
        for (int i = 2; i < w.count && kite < 0; ++i)
            if (w.bodies[static_cast<std::size_t>(i)].category == 5)
                kite = i;
        ASSERT_GE(kite, 2);
        const int top = w.bodies[0].top_speed;
        ASSERT_TRUE(press(*game.walk, "key:+"));
        while (game.pace() < top * 32 - 1)
            game.frame();
        if (!assist)
            game.with_alt("key:b");
        // A still kite a little way ahead, in the tug's path.
        const auto at = w.bodies[0].at;
        put_body(w, kite, at.x / 256, at.y / 256 + 1500, at.z / 256);
        turn_body(w, kite, 0x8000, 0, 0);
        int met = -1, again = -1;
        double slowest = 1e9, backward = 0;
        for (int f = 0; f < 400; ++f) {
            game.frame();
            if (met < 0 && w.bumped_by == kite)
                met = f;
            if (met >= 0) {
                slowest = std::min(slowest, game.pace());
                backward = std::min(backward, game.velocity()[1]);
                if (again < 0 && f > met + 2 && game.pace() >= top * 32 - 40 &&
                    game.velocity()[1] > 0)
                    again = f - met;
            }
        }
        ASSERT_GE(met, 0) << "the tug runs into the kite";
        // (The figures combat_feel.md gives: slowed to about 40 of 90, as momentum has it with a
        // kite of 400 against the tug's 512, never thrown astern, and back at its top speed about
        // 30 frames on, whether the assist is on or off. The share the ram leaves is the same at
        // the shipped speed, with the top at 1,034: between 32 and 48 of every 90.)
        EXPECT_GE(slowest / 32, top * 32 / 90) << "assist " << assist;
        EXPECT_LE(slowest / 32, top * 48 / 90)
            << "the ram slows the tug a great deal, assist " << assist;
        EXPECT_GE(backward, -32.0) << "it is slowed, not thrown astern, assist " << assist;
        ASSERT_GE(again, 0) << "the engines take it up to speed again, assist " << assist;
        EXPECT_GE(again, 20) << "assist " << assist;
        EXPECT_LE(again, 45) << "assist " << assist;
        if (report)
            std::fprintf(stderr,
                         "RAM assist %d: met at frame %d, slowest %.0f of %d, fastest backward "
                         "%.0f (fine units a frame), forward at speed again %d frames on\n",
                         assist, met, slowest / 32, top, -backward / 32, again);
    }
}

TEST(long_ebb_thrust, a_turn_at_full_speed_swings_the_velocity_round_by_the_thrust_or_not_at_all) {
    SKIP_WITHOUT_LARGE_FILES();
    const bool report = std::getenv("EBB_THRUST_REPORT") != nullptr;
    for (const bool assist : {true, false}) {
        thrust_game game;
        ASSERT_TRUE(game.open(2, 1));
        const int top = game.world().bodies[0].top_speed;
        ASSERT_TRUE(press(*game.walk, "key:+"));
        while (game.pace() < top * 32 - 1)
            game.frame();
        if (!assist) {
            // (With the throttle at nothing: at full thrust the engines bend the velocity round
            // by their own thrust, which is what the assist does too.)
            game.with_alt("key:b");
            game.walk->feed(key("key:left_shift", true));
            ASSERT_TRUE(press(*game.walk, "key:_"));
            game.walk->feed(key("key:left_shift", false));
        }
        // The nose is turned to the right for 24 frames and let go; 120 frames on, how far round
        // has the velocity come?
        const auto start = game.world().bodies[0].at;
        for (int f = 0; f < 24; ++f) {
            // (A steering key is taken a frame at a time, as the pilot gives it.)
            game.walk->feed(key("key:right", true));
            game.walk->run_ticks(1);
            game.walk->feed(key("key:right", false));
            game.walk->run_ticks(3);
        }
        for (int f = 0; f < 120; ++f)
            game.frame();
        const auto end = game.world().bodies[0].at;
        const auto& b = game.world().bodies[0];
        const double nose_x = b.facing[1] / 1073741824.0, nose_y = b.facing[4] / 1073741824.0;
        const auto v = game.velocity();
        const double aligned = (v[0] * nose_x + v[1] * nose_y) / std::max(1.0, game.pace());
        if (report)
            std::fprintf(stderr,
                         "TURN assist %d: moved %.0f %.0f units; velocity %.0f%% along the nose "
                         "144 frames after the turn began; speed %.0f of %d\n",
                         assist, (end.x - start.x) / 256.0, (end.y - start.y) / 256.0,
                         100 * aligned, game.pace() / 32, top);
        if (assist)
            EXPECT_GT(aligned, 0.99) << "the assist has brought the velocity round";
        else
            EXPECT_LT(aligned, 0.9) << "coasting, the velocity is where it was";
    }
}

namespace {

/// A sound player with no cues, which notes the name of each cue the game asks for (once a name).
struct heard_cues {
    struct quiet_driver final : starspeed::audio::sound_driver {
        void play(int, int) override {}
        void stop() override {}
        void tick() override {}
    };
    starspeed::audio::cue_map map;
    quiet_driver driver;
    starspeed::audio::cue_player player{map, driver};
    std::vector<std::string> names;
    heard_cues() {
        player.on_unknown([this](std::string_view name) { names.emplace_back(name); });
    }
    bool has(const std::string& name) const {
        return std::ranges::find(names, name) != names.end();
    }
};

} // namespace

TEST(long_ebb_thrust, losing_a_power_cell_at_speed_leaves_the_tug_its_velocity_to_coast_on) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool assist : {true, false}) {
        thrust_game game;
        at_a_pace_of_100(game.run);
        ASSERT_TRUE(game.open(2, 1));
        const int top = game.world().bodies[0].top_speed;
        ASSERT_EQ(top, 1034);
        ASSERT_TRUE(press(*game.walk, "key:+"));
        while (game.pace() < top * 32 - 1)
            game.frame();
        if (!assist)
            game.with_alt("key:b");
        const double before = game.pace();
        game.lose_a_cell();
        game.frame();
        game.frame();
        // (A cell is a half of the speed, 1440 fine units a frame: all that is lost in a frame is
        // what the thrust takes, and the throttle is brought down to what the cells give.)
        EXPECT_GT(game.pace(), before - 3 * game.world().thrust_of_player() - 1)
            << "assist " << assist;
        // (Two cells: 36 * 1,437 / 100 = 517, a half of the top speed, as 45 of 90 was.)
        EXPECT_EQ(game.world().bodies[0].top_speed, 517);
        EXPECT_EQ(game.cockpit->throttle(), 517);
        for (int f = 0; f < 200; ++f)
            game.frame();
        if (assist)
            EXPECT_NEAR(game.pace(), 517 * 32, 2) << "the engines bring it down to what they give";
        else
            EXPECT_NEAR(game.pace(), before, 2) << "with the assist off it coasts for ever";
    }
}

TEST(long_ebb_thrust, losing_every_cell_at_speed_does_not_stop_the_tug_dead) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    ASSERT_TRUE(press(*game.walk, "key:+"));
    while (game.pace() < 72 * 32 - 1)
        game.frame();
    game.with_alt("key:b");
    const double before = game.pace();
    auto& declared = *game.tug().declared();
    for (auto& bay : declared.bays)
        for (auto& part : bay)
            part.part = -1;
    declared.refresh();
    for (int f = 0; f < 20; ++f)
        game.frame();
    EXPECT_EQ(game.cockpit->throttle(), 0);
    EXPECT_NEAR(game.pace(), before, 2) << "without power it still goes the way it was going";
}

TEST(long_ebb_thrust, coming_back_from_the_turret_leaves_the_throttle_where_the_pilot_had_it) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    ASSERT_TRUE(press(*game.walk, "key:+"));
    while (game.pace() < 72 * 32 - 1)
        game.frame();
    // The assist off and the throttle shut: the tug coasts with its engines idle.
    game.with_alt("key:b");
    game.walk->feed(key("key:left_shift", true));
    ASSERT_TRUE(press(*game.walk, "key:_"));
    game.walk->feed(key("key:left_shift", false));
    ASSERT_EQ(game.cockpit->throttle(), 0);
    // To the turret and back (the view key twice): the engines are not set going by it.
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.frame();
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.frame();
    EXPECT_EQ(game.cockpit->throttle(), 0);
    const double kept = game.pace();
    for (int f = 0; f < 10; ++f)
        game.frame();
    EXPECT_NEAR(game.pace(), kept, 2);
}

TEST(long_ebb_thrust, a_tug_moving_backward_or_sideways_with_the_throttle_shut_is_under_way) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game still, moving;
    ASSERT_TRUE(still.open(2, 1, true));
    ASSERT_TRUE(moving.open(2, 1, true));
    still.with_alt("key:b");
    moving.with_alt("key:b");
    moving.world().bodies[0].drift = {0, -2000, 0}; // astern: no speed along the nose
    for (int f = 0; f < 6; ++f) {
        still.frame();
        moving.frame();
    }
    // (This species has a treaty with the player: the approach is answered by its words and the
    // fight goes no further. A ship at rest is not answered; one that moves, any way, is.)
    const std::string treaty = "They do not fight";
    EXPECT_EQ(still.cockpit->banner().find(treaty), std::string::npos)
        << "a ship at rest is not answered";
    EXPECT_NE(moving.cockpit->banner().find(treaty), std::string::npos)
        << "one that moves, any way, is";
}

TEST(long_ebb_thrust, the_engines_note_follows_the_throttle_in_a_change_of_view) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    ASSERT_TRUE(press(*game.walk, "key:+"));
    while (game.pace() < 72 * 32 - 1)
        game.frame();
    game.with_alt("key:b");
    game.walk->feed(key("key:left_shift", true));
    ASSERT_TRUE(press(*game.walk, "key:_"));
    game.walk->feed(key("key:left_shift", false));
    game.frame();
    heard_cues heard;
    game.run.session->set_sound(&heard.player);
    // The throttle is shut (the engines idle) though the tug coasts: the turret hears no hum.
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.frame();
    EXPECT_FALSE(heard.has("effect.cockpit.ship_hum"));
    EXPECT_TRUE(heard.has("control.engines_quiet"));
    // With the throttle up, a change of view hums.
    ASSERT_TRUE(press(*game.walk, "key:space"));
    ASSERT_TRUE(press(*game.walk, "key:+"));
    ASSERT_TRUE(press(*game.walk, "key:space"));
    game.frame();
    EXPECT_TRUE(heard.has("effect.cockpit.ship_hum"));
}

TEST(long_ebb_thrust, the_spindrive_begins_with_the_engines_running_and_no_start_up_note) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    game.run.session->screens().pop();
    // The rush: the drive's own throttle starts at 10, as the engines were at work when it began.
    auto next = game.run.game->make_combat(2, 1, false);
    auto rush = game.run.game->drive_view(std::move(next), 60);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(rush.get());
    ASSERT_NE(cockpit, nullptr);
    ASSERT_TRUE(cockpit->driving());
    heard_cues heard;
    game.run.session->set_sound(&heard.player);
    game.run.session->screens().push(std::move(rush));
    game.walk->run_ticks(8);
    EXPECT_TRUE(cockpit->driving());
    EXPECT_FALSE(heard.has("effect.cockpit.ship_engines_start"));
}

TEST(long_ebb_thrust,
     the_maneuvering_thrusters_push_the_tug_up_and_sideways_and_roll_it_on_the_keys) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    const auto& numbers = game.world().numbers();
    ASSERT_GT(numbers.thruster_heave, 0);
    ASSERT_GT(numbers.thruster_sway, 0);
    ASSERT_GT(numbers.thruster_roll, 0);
    const double up = static_cast<double>(game.world().thruster_accel_of(numbers.thruster_heave));
    ASSERT_GT(up, 0);
    // W held: the tug goes up along its own up axis, a push of the pack's acceleration a frame at
    // most.
    game.walk->feed(key("key:w", true));
    for (int f = 0; f < 6; ++f)
        game.frame();
    game.walk->feed(key("key:w", false));
    auto v = game.velocity();
    EXPECT_GT(v[2], up) << "pushed up for several frames";
    EXPECT_LE(v[2], up * 8);
    EXPECT_NEAR(v[0], 0, 2);
    EXPECT_NEAR(v[1], 0, 2);
    // Let go: the speed the thrusters gave fades (gently: not gone a frame later), and the flight
    // assist brings the tug to rest.
    game.frame();
    EXPECT_GT(game.pace(), 1);
    for (int f = 0; f < 150 && std::abs(game.pace()) > 0.5; ++f)
        game.frame();
    EXPECT_NEAR(game.pace(), 0, 1);
    // D held: to the tug's right. A and D together: nothing.
    game.walk->feed(key("key:d", true));
    for (int f = 0; f < 6; ++f)
        game.frame();
    EXPECT_GT(game.velocity()[0], 0);
    game.walk->feed(key("key:d", false));
    for (int f = 0; f < 150 && std::abs(game.velocity()[0]) > 0.5; ++f)
        game.frame();
    game.walk->feed(key("key:d", true));
    game.walk->feed(key("key:a", true));
    for (int f = 0; f < 6; ++f)
        game.frame();
    EXPECT_NEAR(game.velocity()[0], 0, 1);
    game.walk->feed(key("key:d", false));
    game.walk->feed(key("key:a", false));
    // Q rolls the tug about its nose; the nose does not move.
    const double nose = game.world().bodies[0].facing[4];
    game.walk->feed(key("key:q", true));
    for (int f = 0; f < 6; ++f)
        game.frame();
    game.walk->feed(key("key:q", false));
    EXPECT_NE(game.world().bodies[0].facing[2], 0) << "the up axis has turned about the nose";
    EXPECT_NEAR(game.world().bodies[0].facing[4], nose, 1 << 20);
}

TEST(long_ebb_thrust, r_and_f_push_the_tug_ahead_and_astern_without_moving_the_throttle) {
    SKIP_WITHOUT_LARGE_FILES();
    thrust_game game;
    ASSERT_TRUE(game.open(2, 1));
    ASSERT_GT(game.world().numbers().thruster_surge, 0);
    // R held: a burst ahead along the nose; the throttle stays where it was.
    const int throttle = game.world().player_throttle;
    game.walk->feed(key("key:r", true));
    for (int f = 0; f < 6; ++f)
        game.frame();
    game.walk->feed(key("key:r", false));
    EXPECT_GT(game.velocity()[1], 1) << "R pushed the tug ahead";
    EXPECT_EQ(game.world().player_throttle, throttle);
    for (int f = 0; f < 200 && std::abs(game.pace()) > 0.5; ++f)
        game.frame();
    // F held: a burst astern, which the main drive cannot give.
    game.walk->feed(key("key:f", true));
    for (int f = 0; f < 6; ++f)
        game.frame();
    game.walk->feed(key("key:f", false));
    EXPECT_LT(game.velocity()[1], -1) << "F pushed the tug astern";
    EXPECT_EQ(game.world().player_throttle, throttle);
}
