// For one step: the bounds the code had, beside what the species list answers now.
#include <gtest/gtest.h>

#include "games/common/campaign/game_data_files.h"

#include <set>

using namespace starspeed::games;

namespace {
bool old_counted_in_ending(int species) { return species >= 2 && species < 19; }
bool old_may_hold_a_treaty(int species) { return species >= 2 && species < 31; }
bool old_counted_by_the_second_ending(int species) { return species >= 2 && species < 31; }
} // namespace

TEST(species_bounds, the_species_list_answers_as_the_old_bounds_did) {
    for (const bool second : {false, true}) {
        const auto data = common::shipped_game_data(second ? "starspeed.hyperspeed" : "starspeed.lightspeed");
        ASSERT_TRUE(data);
        // The standings held in bounds, and the counters reset in the first game.
        EXPECT_EQ(data->last_species(), second ? 30 : 18);
        std::set<bool> ending, treaty;
        for (int species = 0; species <= 31; ++species) {
            const bool in_game = data->traits(species) != nullptr;
            const bool counted = in_game && species - 2 < 17;
            EXPECT_EQ(counted, old_counted_in_ending(species)) << species;
            ending.insert(counted);
            treaty.insert(in_game);
            if (second) {
                EXPECT_EQ(in_game, old_may_hold_a_treaty(species)) << species;
                EXPECT_EQ(in_game, old_counted_by_the_second_ending(species)) << species;
            } else {
                // (The first game has no species past its eighteenth: the old bound let such a number through,
                // where there is no treaty to find.)
                EXPECT_EQ(in_game, old_may_hold_a_treaty(species) && species <= 18) << species;
            }
        }
        EXPECT_EQ(ending.size(), 2u);
        EXPECT_EQ(treaty.size(), 2u);
    }
}
