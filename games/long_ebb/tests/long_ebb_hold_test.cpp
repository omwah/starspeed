// How a ship of The Long Ebb comes out of a ram: with the attitude hold of its fights' numbers the
// tumble a bump gives it is ended by the ship's own steering, in a time its torque sets (not by a
// decay that is the same for all), the tug's hold goes when its power cells do and with the
// player's switch, and no ship is left spinning for long. EBB_HOLD_REPORT=1 prints the tumble of
// each kind of ship at each ram speed.
#include "games/common/campaign/campaign.h"
#include "games/common/combat/fight_world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/combat/wide_world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using wide_world = games::combat::wide::wide_world;

/// The frames of a second the bounds below were written by. The fight runs at 15, so their times
/// are in truth seven sixths as long and their rates six sevenths as fast.
constexpr double frames_a_second = 17.5;

/// A kind of ship, and where the fights have it: the fleet it comes in and the size of its bounding
/// radius.
struct kind {
    const char* name;
    int species, level, least, most;
};

constexpr std::array<kind, 4> kinds{{{"hammer", 3, 1, 1500, 2200},
                                     {"skiff", 4, 1, 380, 450},
                                     {"kite", 2, 1, 700, 900},
                                     {"spark", 3, 1, 300, 380}}};

/// The fine units a frame of a closing speed in the fight's speed units.
constexpr int fine_of_speed(int speed) {
    return speed * 32;
}

/// Degrees a second of a spin (about the three axes, in 2^32 to the turn a frame).
double degrees_a_second(const games::combat::wide::vec& spin) {
    const double x = spin.x, y = spin.y, z = spin.z;
    return std::sqrt(x * x + y * y + z * z) / 4294967296.0 * 360 * frames_a_second;
}

/// What a body did after a ram: its fastest tumble and how long it kept above a degree a second.
struct tumble {
    double peak = 0;    ///< degrees a second
    double seconds = 0; ///< from the bump to the last frame above one degree a second
    bool over = true;   ///< it was under a degree a second at the end of the run
};

/// What the tug and the ship it was rammed by did.
struct ram_result {
    bool met = false;
    tumble tug, ship;
};

/// A new game's fight, and the ram of the tug at rest by a ship of one kind coasting at it head on.
struct ram_game {
    ram_game() : run(fresh_dir("starspeed_long_ebb_hold")) {}

    /// Starts the game and opens a fight against `species` at `level`; false if it does not.
    bool open(int species, int level) {
        if (!run.start())
            return false;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !new_game(*walk) || walk->screen_name() != "room.bridge" ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
            return false;
        auto screen = run.game->make_combat(species, level, false);
        cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return false;
        run.session->screens().push(std::move(screen));
        walk->run_ticks(4);
        if (std::getenv("EBB_HOLD_LIST"))
            for (int i = 2; i < world().count; ++i)
                if (world().bodies[static_cast<std::size_t>(i)].category == 5)
                    std::fprintf(stderr, "FLEET %d %d: radius %d\n", species, level,
                                 world().bodies[static_cast<std::size_t>(i)].radius);
        return true;
    }

    /// The world of the fight.
    wide_world& world() { return wide_world_of(*cockpit); }

    /// Takes every ship away but the first whose radius is over `least` and under `most`, held
    /// still; its index.
    int lone(int least, int most) {
        auto& w = world();
        int kept = -1;
        for (int i = 2; i < w.count; ++i) {
            const auto& b = w.bodies[static_cast<std::size_t>(i)];
            if (b.category != 5 || b.state() == 0)
                continue;
            if (kept < 0 && b.radius > least && b.radius < most)
                kept = i;
            else
                w.remove(i);
        }
        if (kept >= 0) {
            auto& b = w.bodies[static_cast<std::size_t>(kept)];
            b.speed = b.turn_rate = b.want_speed = b.accel = 0;
        }
        return kept;
    }

    /// The tug at rest, the ship `closing` speed units at it nose on (its middle `off_centre` units
    /// to one side of the tug's); `frames` frames of it.
    ram_result ram(int ship, int closing, int frames, int off_centre = 0) {
        auto& w = world();
        auto& s = w.bodies[static_cast<std::size_t>(ship)];
        put_body(w, 0, 0, 1400, 0);
        turn_body(w, 0, 0, 0, 0);
        w.bodies[0].speed = 0;
        w.bodies[0].damage_taken = s.damage_taken = 0;
        put_body(w, ship, off_centre, 1400 + 534 + s.radius + 600, 0);
        turn_body(w, ship, 0x8000, 0, 0);
        s.drift = {0, -fine_of_speed(closing), 0};
        w.bumped_by = -1;
        w.events.clear();
        w.player_throttle = -1; // (the tug's engines idle: it is rammed at rest and coasts)
        ram_result out;
        int bump = -1;
        int tug_last = -1, ship_last = -1;
        for (int f = 0; f < frames; ++f) {
            w.step(games::combat::frame_input{}, nullptr);
            if (bump < 0 && w.bumped_by == ship)
                bump = f;
            if (bump < 0)
                continue;
            const double t = degrees_a_second(w.bodies[0].spin);
            const double h = degrees_a_second(s.spin);
            out.tug.peak = std::max(out.tug.peak, t);
            out.ship.peak = std::max(out.ship.peak, h);
            if (t > 1)
                tug_last = f;
            if (h > 1)
                ship_last = f;
        }
        out.met = bump >= 0;
        if (out.met) {
            out.tug.seconds = tug_last < 0 ? 0 : (tug_last - bump + 1) / frames_a_second;
            out.ship.seconds = ship_last < 0 ? 0 : (ship_last - bump + 1) / frames_a_second;
            out.tug.over = tug_last >= frames - 1;
            out.ship.over = ship_last >= frames - 1;
        }
        w.events.clear();
        return out;
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* cockpit = nullptr;
};

} // namespace

TEST(long_ebb_hold, the_pack_gives_ships_an_attitude_hold_and_only_a_slow_decay) {
    SKIP_WITHOUT_LARGE_FILES();
    ram_game game;
    ASSERT_TRUE(game.open(3, 1));
    const auto& numbers = game.world().numbers();
    EXPECT_GT(numbers.hold_torque, 0);
    EXPECT_GT(numbers.hold_mass_ref, 0);
    EXPECT_GT(numbers.hold_power_ref, 0);
    EXPECT_GE(numbers.spin_decay_frames, 100)
        << "(a slow decay is left for what the hold does not work on)";
}

TEST(long_ebb_hold,
     every_kind_of_ship_and_the_tug_stop_tumbling_by_their_own_steering_after_a_ram) {
    SKIP_WITHOUT_LARGE_FILES();
    const bool report = std::getenv("EBB_HOLD_REPORT") != nullptr;
    for (const auto& k : kinds) {
        ram_game game;
        ASSERT_TRUE(game.open(k.species, k.level)) << k.name;
        const int ship = game.lone(k.least, k.most);
        ASSERT_GE(ship, 2) << k.name << " is in its fleet";
        for (const int off : {0, 250})
            for (const int closing : {220, 280, 340, 735}) {
                const auto r = game.ram(ship, closing, 700, off);
                ASSERT_TRUE(r.met) << k.name << " at " << closing;
                if (report)
                    std::fprintf(stderr,
                                 "RAM %-6s %3d off %3d: tug peak %5.1f deg/s %5.1f s; ship peak "
                                 "%5.1f deg/s %5.1f s\n",
                                 k.name, closing, off, r.tug.peak, r.tug.seconds, r.ship.peak,
                                 r.ship.seconds);
                // Nothing is tumbling at the end, and the tumble ends within a time the torque
                // gives.
                EXPECT_FALSE(r.tug.over)
                    << k.name << " at " << closing << ": the tug still tumbles";
                EXPECT_FALSE(r.ship.over)
                    << k.name << " at " << closing << ": the ship still tumbles";
                EXPECT_LE(r.tug.seconds, 4.5) << k.name << " at " << closing;
                EXPECT_LE(r.ship.seconds, 7.0) << k.name << " at " << closing;
            }
    }
}

TEST(long_ebb_hold, a_tug_with_no_power_or_its_hold_switched_off_tumbles_on) {
    SKIP_WITHOUT_LARGE_FILES();
    ram_game game;
    ASSERT_TRUE(game.open(3, 1));
    const int hammer = game.lone(1500, 2200);
    ASSERT_GE(hammer, 2);
    auto& world = game.world();
    const int power = world.bodies[0].top_speed;
    ASSERT_GT(power, 0);
    const auto held = game.ram(hammer, 735, 400, 250);
    ASSERT_TRUE(held.met);
    EXPECT_LE(held.tug.seconds, 2.5) << "the hold ends the tumble";
    // No power cells: no torque, and the spin goes only by the slow decay of the pack.
    world.bodies[0].top_speed = 0;
    const auto dead = game.ram(hammer, 735, 400, 250);
    EXPECT_GE(dead.tug.seconds, 5.0) << "the tug has no torque to stop with";
    EXPECT_GE(dead.tug.peak, held.tug.peak - 1);
    EXPECT_LE(dead.ship.seconds, 2.5) << "the hammer holds itself";
    // The switch.
    world.bodies[0].top_speed = power;
    world.hold_player = false;
    EXPECT_GE(game.ram(hammer, 735, 400, 250).tug.seconds, 5.0);
    world.hold_player = true;
    EXPECT_LE(game.ram(hammer, 735, 400, 250).tug.seconds, 2.5);
    // A tug with a third of its power has the third of its torque: it takes longer than the whole,
    // and far less than none.
    world.bodies[0].top_speed = power / 3;
    const auto weak = game.ram(hammer, 735, 400, 250);
    EXPECT_GT(weak.tug.seconds, held.tug.seconds);
    EXPECT_LT(weak.tug.seconds, dead.tug.seconds);
}
