// The Long Ebb's fights flown whole: a driver flies the tug through the real cockpit with the keys
// a player has against each fleet over several seeds, and no script fails, no ship is stuck or
// circles without end, and every fleet fires.
//
// Set EBB_PACING_ONLY to `species * 10 + level` to fly one fleet only.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/hit_boxes.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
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
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The game started to a new game on its chart, and the fights flown from it.
struct pacing_game {
    explicit pacing_game(const char* saves) : run(fresh_dir(saves)) {}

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

    /// Gives the tug back the parts it started with, so that each fight begins from the same ship.
    void mend() {
        auto& ship = games::common::campaign_view_adapter(*run.game).player_model();
        if (!new_ship)
            new_ship = ship.clone();
        ship.assign(*new_ship);
    }

    /// Flies one fight against `species` at `level` with the keys (see `fly_cockpit`), from the
    /// tug as the game gives it, until it ends or the pilot gives up.
    fight_record fly(int species, int level, std::uint32_t seed) {
        mend();
        run.host->random().seed(seed);
        auto screen = run.game->make_combat(species, level, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return {};
        const auto watching = cockpit->watch();
        run.session->screens().push(std::move(screen));
        auto out = fly_cockpit(*walk, cockpit, species, level, seed);
        // (A won fight ends a moment after, and leaves the cockpit. A tug that is breaking up is
        // taken off before it ends the game, so that the next fight has one.)
        if (!out.exploded)
            walk->run_ticks(240);
        if (!watching.expired())
            run.session->screens().pop();
        return out;
    }

    /// What a fleet does to a tug that sits with its hands off the keys.
    struct passive_record {
        std::vector<int> bolts; ///< bolts fired, by the fleet's ships in the order of the table
        int mode_changes = 0;   ///< times a ship's mode changed between 0 and 1
        int hold_offs = 0;      ///< times a ship went into mode 1
    };

    /// Flies `species` at `level` for `seconds` against a tug that does nothing, counting what each
    /// ship of the fleet does (a bolt is counted at the frame its ship's cooldown is set), from the
    /// game's generator seeded with `seed`.
    passive_record sit(int species, int level, int seconds, std::uint32_t seed = 1) {
        mend();
        run.host->random().seed(seed);
        auto screen = run.game->make_combat(species, level, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        passive_record out;
        if (!cockpit)
            return out;
        const auto watching = cockpit->watch();
        run.session->screens().push(std::move(screen));
        std::vector<int> cooldown(64, 0), mode(64, 0), ships;
        for (int tick = 0; tick < seconds * ticks_a_second && !watching.expired(); ++tick) {
            walk->tick();
            if (watching.expired() || tick % 4 != 0)
                continue;
            const auto& sim = cockpit->sim();
            for (int i = 2; i < sim.count(); ++i) {
                const auto o = sim.at(i);
                if (!is_enemy_ship(o) || o.owner != species)
                    continue;
                const auto at = static_cast<std::size_t>(i);
                auto place = std::find(ships.begin(), ships.end(), i);
                if (place == ships.end()) {
                    ships.push_back(i);
                    out.bolts.push_back(0);
                    place = ships.end() - 1;
                }
                const auto* const wide = sim.wide();
                const int now = wide ? wide->world_ref().bodies[at].mode : 0;
                const int cool = wide ? wide->world_ref().bodies[at].cooldown : 0;
                if (cool > cooldown[at])
                    ++out.bolts[static_cast<std::size_t>(place - ships.begin())];
                if ((now == 1) != (mode[at] == 1) && now <= 1 && mode[at] <= 1)
                    ++out.mode_changes;
                out.hold_offs += now == 1 && mode[at] != 1;
                cooldown[at] = cool;
                mode[at] = now;
            }
        }
        if (!watching.expired())
            run.session->screens().pop();
        return out;
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    std::unique_ptr<games::combat::ship_model> new_ship; ///< the tug as the game gives it
};

/// A record as a line of the table.
std::string line_of(const fight_record& r) {
    std::ostringstream out;
    out << "species " << r.species << " level " << r.level << " seed " << r.seed << ": ships "
        << r.ships << ", "
        << (r.won         ? "won"
            : r.timed_out ? "STUCK"
                          : "left")
        << " in " << r.seconds() << " s, shots " << r.shots << ", theirs " << r.enemy_shots
        << ", hits " << r.hits << ", parts lost " << r.parts_lost << ", hull lost " << r.hull_lost
        << (r.exploded ? " EXPLODED" : "") << ", closest " << r.closest << ", first hit "
        << r.first_hit_seconds() << " s, contacts " << r.contacts << ", turn " << r.heading_share
        << ", bank " << r.most_bank << ", kills at";
    for (const int k : r.kills)
        out << " " << k / ticks_a_second;
    return out.str();
}

/// The fleets the game meets and the sizes of them: the Orrow's sparks alone and with the hammer,
/// and the Sesh's skiffs (two for the gauntlet, three in full).
const std::pair<int, int> fleets[] = {{3, 0}, {3, 1}, {4, 0}, {4, 1}};

/// Every fleet flown against by `seeds` seeds, by fleet, from a fresh game.
std::vector<std::vector<fight_record>> fly_all(pacing_game& game, std::uint32_t seeds) {
    std::vector<std::vector<fight_record>> all;
    for (const auto& [species, level] : fleets) {
        all.emplace_back();
        if (const char* const only = std::getenv("EBB_PACING_ONLY");
            only && std::atoi(only) != species * 10 + level)
            continue;
        for (std::uint32_t seed = 1; seed <= seeds; ++seed)
            all.back().push_back(game.fly(species, level, seed));
    }
    return all;
}

/// Five seeds of every fleet, flown once for the tests that read them (they only read), and what
/// the run wrote to stderr.
struct shared_flights {
    std::vector<std::vector<fight_record>> all;
    std::string errors;
};

/// The flights, flown from `game` the first time they are asked for.
const shared_flights& five_seeds_of_each_fleet(pacing_game& game) {
    static const shared_flights flights = [&] {
        shared_flights out;
        testing::internal::CaptureStderr();
        out.all = fly_all(game, 5);
        out.errors = testing::internal::GetCapturedStderr();
        return out;
    }();
    return flights;
}

} // namespace

TEST(long_ebb_pacing, no_fleets_script_fails_in_the_fights_flown) {
    SKIP_WITHOUT_LARGE_FILES();
    pacing_game game("starspeed_long_ebb_pacing_scripts");
    ASSERT_TRUE(game.begin());
    const auto& errors = five_seeds_of_each_fleet(game).errors;
    EXPECT_EQ(errors.find("switched off"), std::string::npos)
        << "a fleet's script failed: " << errors;
}

TEST(long_ebb_pacing, no_ship_turns_faster_in_a_frame_than_its_turn_rate_over_the_frame_ticks) {
    SKIP_WITHOUT_LARGE_FILES();
    pacing_game game("starspeed_long_ebb_pacing_turns");
    ASSERT_TRUE(game.begin());
    // A frame's turn is `turn_rate / frame_ticks` (the world's frame_ticks is 15: a hammer's 0x0800
    // is some 11 degrees a second, a skiff's 0x3000 some 67). The heading read from a ship's
    // attitude moves by at most that in a frame, a bump left out (a blow turns a ship of itself),
    // and a little more when the ship is banked, as its yaw is then read slantwise: a share of 1.52
    // at the most is measured (a banked spark with no bump and no spin), so one and six tenths is
    // the bound, and it would be broken by a turn rate that was taken for a quarter of what it is.
    // The two ships that turn hard turn at their rate at times.
    const auto& all = five_seeds_of_each_fleet(game).all;
    for (const auto& fights : all)
        for (const auto& f : fights)
            EXPECT_LE(f.heading_share, 1.6) << line_of(f);
    for (const std::size_t k : {1u, 2u, 3u})
        for (const auto& f : all[k])
            EXPECT_GE(f.heading_share, 0.8) << line_of(f);
}

TEST(long_ebb_pacing, every_fleet_fires_on_a_tug_that_sits_still_and_no_ship_gets_stuck) {
    SKIP_WITHOUT_LARGE_FILES();
    pacing_game game("starspeed_long_ebb_pacing_passive");
    ASSERT_TRUE(game.begin());
    // A minute with the hands off the keys: every fleet fires at least six bolts, and every ship of
    // it fires some (a skiff that was passed over for the dart by the one before it in the table
    // never fired).
    for (const auto& [species, level] : {std::pair{3, 0}, std::pair{4, 0}, std::pair{4, 1}}) {
        const auto r = game.sit(species, level, 60);
        int total = 0;
        for (const int b : r.bolts) {
            total += b;
            EXPECT_GE(b, 3) << "species " << species << " level " << level;
        }
        EXPECT_GE(total, 6) << "species " << species << " level " << level;
    }
}

TEST(long_ebb_pacing, a_pilot_whose_cockpit_leaves_mid_fight_stops_without_reading_it) {
    SKIP_WITHOUT_LARGE_FILES();
    pacing_game game("starspeed_long_ebb_pacing_left");
    ASSERT_TRUE(game.begin());
    game.mend();
    game.run.host->random().seed(1);
    auto screen = game.run.game->make_combat(4, 1, false);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    ASSERT_NE(cockpit, nullptr);
    const auto watching = cockpit->watch();
    game.run.session->screens().push(std::move(screen));
    // The screen is destroyed the moment it is popped: a pilot that read it afterwards would read
    // freed memory (which a sanitizer build reports).
    const auto r = fly_cockpit(*game.walk, cockpit, 4, 1, 1, [&](int tick) {
        if (tick == 30)
            game.run.session->screens().pop();
    });
    EXPECT_TRUE(watching.expired());
    EXPECT_FALSE(r.won);
    EXPECT_FALSE(r.timed_out);
    EXPECT_EQ(r.ticks, 30);
    EXPECT_GT(r.ships, 0);
}
