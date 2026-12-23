// How the default ending rules reckon an expedition: the original games' record of the first
// game's 17 aliens, and a record of a game's own species, which gives the same outcome wherever
// the game has no more than those 17.
#include "games/common/campaign/ending_reckoner.h"
#include "games/dos16/campaign/original_ending.h"

#include <cstddef>
#include <gtest/gtest.h>
#include <random>

using namespace starspeed::games::common;
using starspeed::games::first_game_aliens;

namespace {

/// A record of `count` species drawn from `random`.
expedition_record drawn(std::mt19937& random, std::size_t count) {
    auto in = [&](int low, int high) {
        return std::uniform_int_distribution<int>(low, high)(random);
    };
    expedition_record r;
    r.cluster = in(0, 3);
    for (auto& held : r.resources)
        held = static_cast<std::int16_t>(in(0, 12));
    r.colony = in(0, 5);
    r.score = in(0, 40000);
    r.species.resize(count);
    for (auto& s : r.species) {
        s.destroyed = in(0, 1) != 0;
        s.signed_treaty = in(0, 1) != 0;
        s.in_cluster = in(0, 1) != 0;
        s.weights = {in(0, 30), in(0, 30)};
    }
    return r;
}

/// The same record as the first game's 17 aliens: a species it does not reach keeps no system.
expedition_record as_seventeen(expedition_record r) {
    expedition_record::standing absent;
    absent.destroyed = true;
    r.species.resize(first_game_aliens, absent);
    return r;
}

void expect_same(const ending_outcome& a, const ending_outcome& b) {
    EXPECT_EQ(a.rating, b.rating);
    EXPECT_EQ(a.variant, b.variant);
    EXPECT_EQ(a.resources, b.resources);
    EXPECT_EQ(a.danger, b.danger);
    EXPECT_EQ(a.colonists_lost, b.colonists_lost);
}

} // namespace

TEST(ending_reckoner, a_games_own_species_are_counted_from_two_to_its_highest) {
    const auto own = make_own_species_reckoner();
    EXPECT_EQ(own->species_count(3), 2u);
    EXPECT_EQ(own->species_count(30), 29u);
    EXPECT_EQ(own->species_count(1), 0u);
    EXPECT_EQ(own->species_count(0), 0u);
    // (An original game's record is the first game's 17 aliens, whatever its data has.)
    const auto original = make_original_ending_reckoner();
    for (const int highest : {0, 3, 18, 30})
        EXPECT_EQ(original->species_count(highest), first_game_aliens);
}

TEST(ending_reckoner, a_record_of_up_to_seventeen_species_comes_out_as_the_first_games) {
    const auto own = make_own_species_reckoner();
    const auto original = make_original_ending_reckoner();
    std::mt19937 random(7);
    for (int round = 0; round < 2000; ++round) {
        const auto count = static_cast<std::size_t>(round % 18);
        const auto r = drawn(random, count);
        const int noise = static_cast<int>(random() % 0x10000);
        expect_same(own->outcome(r, noise), original->outcome(as_seventeen(r), noise));
        EXPECT_EQ(own->rating(r), original->rating(as_seventeen(r)));
        // (And the record of all 17 is the first game's as it was.)
        const auto all = drawn(random, first_game_aliens);
        expect_same(outcome_of(all, noise), outcome_of(ending_state_of(all), noise));
    }
}

TEST(ending_reckoner, a_game_of_more_species_counts_them_all) {
    expedition_record r;
    r.cluster = 1;
    r.species.resize(20);
    r.species[18].destroyed = true; // (species 20)
    r.species[18].weights.destroyed = 9;
    EXPECT_EQ(make_own_species_reckoner()->rating(r), 9);
    // (The first game's record has no room for it.)
    EXPECT_EQ(make_original_ending_reckoner()->rating(r), 0);
}

TEST(ending_reckoner, only_the_original_games_have_the_sentence_plan) {
    ending_words words;
    words.file.assign(ending_words::file_count, "w");
    words.program.assign(ending_words::program_count, "p");
    const auto r = as_seventeen({});
    EXPECT_FALSE(make_own_species_reckoner()->page(r, words, {}));
    EXPECT_TRUE(make_original_ending_reckoner()->page(r, words, {}));
}
