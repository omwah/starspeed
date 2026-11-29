// For one step: the tables the code had, beside the tables read as data.
#include <gtest/gtest.h>

#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/travel.h"

#include <random>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace starspeed::games;

TEST(old_encounters, the_tables_read_meet_whom_the_old_ones_did) {
    for (const bool second : {false, true}) {
        const auto data = common::shipped_game_data(second ? "starspeed.hyperspeed" : "starspeed.lightspeed");
        ASSERT_TRUE(data) << data.error().message;
        std::mt19937 rng(41);
        const auto rnd = [&](int lo, int hi) { return lo + static_cast<int>(rng() % static_cast<unsigned>(hi - lo + 1)); };
        std::set<int> levels, seen_species;
        int nothing = 0;
        // (The first game has two clusters, the second four; no cluster beyond them has a table.)
        for (int cluster = 0; cluster <= 5; ++cluster)
            for (int first = 0; first < 8; ++first)
                for (int pick = 0; pick < 63; ++pick)
                    for (int round = 0; round < 60; ++round) {
                        common::encounter_world w;
                        w.cluster = cluster;
                        w.hyperspeed = second;
                        w.table = data->encounters_of(cluster);
                        w.never_met = [&](int species) {
                            const auto* traits = data->traits(species);
                            return traits && traits->never_met_on_journeys;
                        };
                        const int count = rnd(0, 30), reach = round % 2 ? 60 : 250;
                        for (int i = 0; i < count; ++i)
                            w.systems.push_back({static_cast<std::int16_t>(rnd(-reach, reach)),
                                                 static_cast<std::int16_t>(rnd(-reach, reach)),
                                                 static_cast<std::int16_t>(rnd(-reach, reach)),
                                                 rnd(0, second ? 30 : 18)});
                        const unsigned living = rng() | rng(), treaties = rng() & rng() & rng();
                        w.lives = [&](int species) { return (living >> (species & 31) & 1) != 0 || round < 20; };
                        w.signed_treaty = [&](int species) { return (treaties >> (species & 31) & 1) != 0 && round >= 20; };
                        const int forced = round % 11 == 0 ? rnd(2, 18) : 0;
                        const auto run = [&](bool old) {
                            int force = forced, draws = 0;
                            w.forced = &force;
                            w.random = [&] { return draws++ == 0 ? first : pick; };
                            const auto met = old ? common::roll_encounter_by_number(w) : common::roll_encounter(w);
                            return std::tuple{met.species, met.level, draws, force};
                        };
                        const auto before = run(true), now = run(false);
                        ASSERT_EQ(now, before) << "cluster " << cluster << " first " << first << " pick " << pick
                                               << " round " << round << " second game " << second;
                        if (std::get<0>(now) == -1)
                            ++nothing;
                        else if (forced == 0) // (a species that finds the ship may be any)
                            seen_species.insert(std::get<0>(now)), levels.insert(std::get<1>(now));
                    }
        EXPECT_GT(nothing, 1000);
        EXPECT_EQ(levels, (std::set<int>{2, 3}));
        EXPECT_FALSE(seen_species.contains(13));
        EXPECT_GE(seen_species.size(), second ? 27u : 16u);
    }
}
