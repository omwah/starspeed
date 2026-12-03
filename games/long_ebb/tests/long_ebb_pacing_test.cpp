// The pacing of The Long Ebb's fights: a driver that flies the tug through the real cockpit with
// the keys a player has, turns to the ship that is nearest its sights, leads it and fires, against
// each fleet over several seeds, and records how long a fight lasts, how much of the ship it costs
// and how many shots it takes. The numbers it checks are the game's (`rules/fight.json`,
// `scripts/fights.lua`).
//
// Set EBB_PACING_REPORT to a file name to have the table appended there; EBB_PACING_ONLY to
// `species * 10 + level` to fly one fleet only; EBB_PACING_TRACE to `from:to:every` (in ticks) to
// have the fight's objects written to stderr.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/combat.h"
#include "games/common/combat/world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <numeric>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The ticks in a second of the game's clock.
constexpr int ticks_a_second = 70;
/// The most a fight is let run before it is called stuck: three minutes.
constexpr int give_up_ticks = 180 * ticks_a_second;
/// How many units a bolt of the tug's gun flies in one frame of the fight (its speed of 300, a
/// frame being four ticks).
constexpr double gun_units_a_frame = 37.5;

/// What one fight came to.
struct fight_record {
    int species = 0, level = 0;
    std::uint32_t seed = 0;
    bool won = false;       ///< the fleet was cleared or ran
    bool timed_out = false; ///< still going when the driver gave up
    int ticks = 0;          ///< from the first tick the driver flew to the end of the fight
    int shots = 0;          ///< shots of the main gun
    int enemy_shots = 0;    ///< bolts the fleet fired
    int hits = 0;           ///< points of damage that reached the ship
    int parts_lost = 0;     ///< working parts of the ship that were broken or upset
    int ships = 0;          ///< ships of the fleet at the start
    int closest = 1 << 30;  ///< the least gap between a ship of the fleet and the tug
    std::vector<int> kills; ///< the tick each ship of the fleet was gone at
    double seconds() const { return static_cast<double>(ticks) / ticks_a_second; }
};

/// The working parts of the ship's bays.
int working_parts(const games::combat::ship_model& ship) {
    int working = 0;
    for (int bay = 0; bay < ship.bay_count(); ++bay)
        for (int socket = 0; socket < ship.socket_count(bay); ++socket)
            working += ship.is_fitted(bay, socket) && ship.is_working(bay, socket);
    return working;
}

/// Whether the object is a ship of an enemy fleet.
bool is_enemy_ship(const games::combat::object& o) {
    return o.category == 5 && o.owner >= 2 && o.owner < 0x80;
}

/// Whether the tick is one to trace: EBB_PACING_TRACE is `from:to:every` in ticks.
bool tracing(int tick) {
    const char* const text = std::getenv("EBB_PACING_TRACE");
    int from = 0, to = 0, every = 0;
    return text && std::sscanf(text, "%d:%d:%d", &from, &to, &every) == 3 && tick >= from &&
           tick < to && tick % every == 0;
}

/// Writes the fight's objects to stderr: each ship's place, how it sees the tug and how the tug
/// sees it.
void trace(const games::combat::world& world, int tick) {
    const auto& me = world.objects[0];
    std::fprintf(stderr, "t%d tug heading %u pitch %u roll %u\n", tick, me.heading, me.pitch,
                 me.roll);
    for (int i = 2; i < world.count; ++i) {
        const auto& o = world.objects[static_cast<std::size_t>(i)];
        if (o.state() == 0)
            continue;
        const auto seen = games::combat::aim_at(me, o);
        const auto sees = games::combat::aim_at(o, me);
        std::fprintf(stderr,
                     "   #%d state %x owner %d at %d %d %d hull %d damage %d, tug sees yaw %d "
                     "pitch %d gap %d; it sees yaw %d pitch %d, mode %d cooldown %d speed %d\n",
                     i, o.state(), o.owner, o.x, o.y, o.z, o.hull, o.damage_taken, seen.yaw_error,
                     seen.pitch_error, seen.gap, sees.yaw_error, sees.pitch_error, o.mode,
                     o.cooldown, o.speed);
    }
}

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
        if (!press(*walk, "key:return") || walk->screen_name() != "talk" ||
            !leave_the_talk(*walk, *run.session) || walk->screen_name() != "chart")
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

    /// The key to hold for the turn the tug still has to make toward the target, if any: the axis
    /// that is further off goes first, as one steering key is taken a frame.
    static const char* steering_key(int yaw, int pitch, int centre) {
        const bool yaw_off = std::abs(yaw) > centre, pitch_off = std::abs(pitch) > centre;
        if (yaw_off && (!pitch_off || std::abs(yaw) >= 2 * std::abs(pitch)))
            return yaw > 0 ? "key:right" : "key:left";
        if (pitch_off)
            return pitch > 0 ? "key:up" : "key:down";
        return nullptr;
    }

    /// Flies one fight against `species` at `level` with the keys, until it ends or the driver
    /// gives up. The tug stands still. Every frame the driver picks the ship nearest the sights
    /// (one with its nose on the tug counts as nearer), aims where it will be when a bolt gets
    /// there, turns until it is in the middle of the sights, and holds the fire key down while it
    /// is near enough for the shot to hit. The seed sets how long the pilot takes to react (up to
    /// two seconds) and how true the aim must be before the gun fires.
    fight_record fly(int species, int level, std::uint32_t seed) {
        fight_record out;
        out.species = species, out.level = level, out.seed = seed;
        mend();
        run.host->random().seed(seed);
        auto screen = run.game->make_combat(species, level, false);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return out;
        const auto watching = cockpit->watch();
        run.session->screens().push(std::move(screen));
        const auto& world = cockpit->world();
        const int working_at_start = working_parts(cockpit->ship_model());
        for (const auto& o : world.objects)
            out.ships += is_enemy_ship(o) && o.owner == species;
        // (The fire key counts once it has been seen up.)
        walk->run_ticks(8 + (seed * 37) % 140);
        const double exactness = 0.5 + 0.1 * (seed % 5);
        bool firing = false;
        std::vector<bool> shot_slot(world.objects.size(), false),
            enemy_slot(world.objects.size(), false);
        for (int tick = 0; tick < give_up_ticks && !watching.expired() && !cockpit->won(); ++tick) {
            if (tick % 4 == 0) {
                int nearest = -1, nearest_off = 1 << 30;
                for (int i = 2; i < world.count; ++i) {
                    const auto& o = world.objects[static_cast<std::size_t>(i)];
                    if (!is_enemy_ship(o))
                        continue;
                    const auto theirs = games::combat::aim_at(o, world.objects[0]);
                    const auto mine = games::combat::aim_at(world.objects[0], o);
                    const int off = std::abs(mine.yaw_error) + std::abs(mine.pitch_error) -
                                    (std::abs(theirs.yaw_error) < 0x1000 ? 0x800 : 0);
                    if (off < nearest_off)
                        nearest = i, nearest_off = off;
                }
                if (tracing(tick))
                    trace(world, tick);
                bool aligned = false;
                if (nearest >= 0) {
                    const auto& target = world.objects[static_cast<std::size_t>(nearest)];
                    // Where the ship will be when a bolt gets to it.
                    auto ahead = target;
                    const auto now = games::combat::aim_at(world.objects[0], target);
                    const double frames =
                        std::hypot(std::hypot(now.dx, now.dy), now.dz) / gun_units_a_frame;
                    ahead.x = static_cast<std::int16_t>(target.x +
                                                        (target.x - target.previous_x) * frames);
                    ahead.y = static_cast<std::int16_t>(target.y +
                                                        (target.y - target.previous_y) * frames);
                    ahead.z = static_cast<std::int16_t>(target.z +
                                                        (target.z - target.previous_z) * frames);
                    const auto a = games::combat::aim_at(world.objects[0], ahead);
                    // The angle the ship covers at this distance (65536 to a turn).
                    const double distance = std::hypot(std::hypot(a.dx, a.dy), a.dz) + 1;
                    const int tolerance =
                        std::clamp(static_cast<int>(10430.0 * target.radius / distance * exactness),
                                   0x40, 0x1000);
                    if (const char* const turn =
                            steering_key(a.yaw_error, a.pitch_error, std::max(0x20, tolerance / 4)))
                        walk->feed(key(turn, true));
                    aligned = std::abs(a.yaw_error) <= tolerance &&
                              std::abs(a.pitch_error) <= tolerance && a.gap < 3000;
                }
                if (aligned != firing) {
                    walk->feed(key("key:return", aligned));
                    firing = aligned;
                }
            } else if (tick % 4 == 1) {
                for (const char* code : {"key:right", "key:left", "key:up", "key:down"})
                    walk->feed(key(code, false));
            }
            walk->tick();
            ++out.ticks;
            int left = 0;
            for (int i = 2; i < world.count; ++i) {
                const auto& o = world.objects[static_cast<std::size_t>(i)];
                if (is_enemy_ship(o) && o.owner == species) {
                    ++left;
                    out.closest =
                        std::min<int>(out.closest, games::combat::aim_at(world.objects[0], o).gap);
                }
            }
            while (static_cast<int>(out.kills.size()) < out.ships - left)
                out.kills.push_back(out.ticks);
            for (std::size_t i = 0; i < shot_slot.size(); ++i) {
                const auto& o = world.objects[i];
                const bool theirs = o.category == 1 && o.owner >= 2 && o.owner < 0x80;
                out.enemy_shots += theirs && !enemy_slot[i];
                enemy_slot[i] = theirs;
                const bool mine = o.state() == 0x101 && o.model == 4;
                out.shots += mine && !shot_slot[i];
                shot_slot[i] = mine;
            }
        }
        out.timed_out = !watching.expired() && !cockpit->won();
        out.won = cockpit->won();
        out.hits = cockpit->hits_taken();
        out.parts_lost = working_at_start - working_parts(cockpit->ship_model());
        if (firing)
            walk->feed(key("key:return", false));
        // (A won fight ends a moment after, and leaves the cockpit.)
        walk->run_ticks(240);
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
        << ", hits " << r.hits << ", parts lost " << r.parts_lost << ", closest " << r.closest
        << ", kills at";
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

/// The mean of a measure over a fleet's fights.
template <class Measure> double mean_of(const std::vector<fight_record>& fights, Measure measure) {
    double total = 0;
    for (const auto& f : fights)
        total += measure(f);
    return fights.empty() ? 0 : total / static_cast<double>(fights.size());
}

} // namespace

TEST(long_ebb_pacing, a_fight_with_each_fleet_lasts_twenty_to_sixty_seconds_and_can_be_won) {
    SKIP_WITHOUT_LARGE_FILES();
    pacing_game game("starspeed_long_ebb_pacing");
    ASSERT_TRUE(game.begin());
    testing::internal::CaptureStderr();
    const auto all = fly_all(game, 5);
    const auto errors = testing::internal::GetCapturedStderr();
    EXPECT_EQ(errors.find("switched off"), std::string::npos)
        << "a fleet's script failed: " << errors;
    std::string table;
    for (const auto& fights : all)
        for (const auto& f : fights)
            table += line_of(f) + "\n";
    if (const char* const file = std::getenv("EBB_PACING_REPORT"))
        std::ofstream(file, std::ios::app) << table;
    for (const auto& fights : all) {
        if (fights.empty())
            continue;
        const auto& first = fights.front();
        for (const auto& f : fights) {
            EXPECT_TRUE(f.won) << "the starting tug cannot win: " << line_of(f);
            EXPECT_GE(f.seconds(), 12) << line_of(f);
            EXPECT_LE(f.seconds(), 65) << line_of(f);
        }
        const double seconds = mean_of(fights, [](const auto& f) { return f.seconds(); });
        EXPECT_GE(seconds, 18) << "species " << first.species << " level " << first.level;
        EXPECT_LE(seconds, 55) << "species " << first.species << " level " << first.level;
    }
}

TEST(long_ebb_pacing, the_hammers_are_the_hard_fight_and_the_skiffs_a_nuisance) {
    SKIP_WITHOUT_LARGE_FILES();
    pacing_game game("starspeed_long_ebb_pacing_hard");
    ASSERT_TRUE(game.begin());
    const auto all = fly_all(game, 5);
    const auto& sparks = all[0];
    const auto& hammers = all[1];
    const auto& gauntlet = all[2];
    const auto& skiffs = all[3];
    const auto lost = [](const auto& f) { return f.parts_lost; };
    // The hammer costs the tug the most of its parts, and not so many that it cannot go on.
    EXPECT_GT(mean_of(hammers, lost), mean_of(skiffs, lost));
    EXPECT_GT(mean_of(hammers, lost), mean_of(sparks, lost));
    EXPECT_GE(mean_of(hammers, lost), 3);
    for (const auto& f : hammers)
        EXPECT_LE(f.parts_lost, 14) << line_of(f);
    // It closes in on the tug until it bumps it.
    for (const auto& f : hammers)
        EXPECT_LT(f.closest, 250) << line_of(f);
    // The skiffs hit now and then, and the fight does not leave the tug in pieces.
    EXPECT_GT(mean_of(skiffs, [](const auto& f) { return f.hits; }), 0);
    EXPECT_GT(mean_of(skiffs, [](const auto& f) { return f.enemy_shots; }), 5);
    for (const auto& f : gauntlet)
        EXPECT_LE(f.parts_lost, 6) << line_of(f);
    for (const auto& f : skiffs)
        EXPECT_LE(f.parts_lost, 8) << line_of(f);
}

TEST(long_ebb_pacing, a_tug_that_has_lost_its_lenses_can_still_hurt_the_big_hulls) {
    SKIP_WITHOUT_LARGE_FILES();
    pacing_game game("starspeed_long_ebb_pacing_bare");
    ASSERT_TRUE(game.begin());
    // (The Cast off route sells the lance's parts: the bare gun of 90 must still do harm.)
    auto& ship = games::common::campaign_view_adapter(*game.run.game).player_model();
    const int lance = 1;
    for (int socket = 0; socket < ship.socket_count(lance); ++socket)
        if (ship.is_fitted(lance, socket) && socket >= 3)
            ship.take(lance, socket);
    game.new_ship = ship.clone();
    ASSERT_EQ(ship.main_gun_damage(), 90) << "the lenses are gone";
    const auto r = game.fly(4, 0, 1);
    EXPECT_TRUE(r.won) << line_of(r);
}
