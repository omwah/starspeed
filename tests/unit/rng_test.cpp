#include "core/rng.h"

#include <gtest/gtest.h>

using namespace starspeed::core;

TEST(msc_lcg, matches_the_microsoft_c_sequence) {
    // The well-known first values of MSVC rand() after srand(1).
    msc_lcg r(1);
    EXPECT_EQ(r.next15(), 41);
    EXPECT_EQ(r.next15(), 18467);
    EXPECT_EQ(r.next15(), 6334);
    EXPECT_EQ(r.next15(), 26500);
    EXPECT_EQ(r.next15(), 19169);
}

TEST(msc_lcg, is_reproducible_from_a_seed) {
    msc_lcg a(1234), b(1);
    b.seed(1234);
    for (int i = 0; i < 100; ++i)
        EXPECT_EQ(a.next15(), b.next15());
}

TEST(rng, below_scales_by_shift) {
    msc_lcg r(1);
    // next15 = 41 -> (41 * 100) >> 15 = 0 ; next 18467 -> (18467*100)>>15 = 56
    EXPECT_EQ(r.below(100), 0);
    EXPECT_EQ(r.below(100), 56);
}

TEST(rng, below_stays_in_range) {
    msc_lcg r(99);
    for (int i = 0; i < 10000; ++i)
        EXPECT_LT(r.below(7), 7);
}

TEST(shared_rng, copies_draw_from_one_stream_and_a_seed_makes_a_stream_of_its_own) {
    starspeed::core::shared_rng game(7);
    starspeed::core::shared_rng screen = game;
    starspeed::core::msc_lcg alone(7);
    EXPECT_TRUE(screen.same_stream(game));
    EXPECT_EQ(game.next15(), alone.next15());
    EXPECT_EQ(screen.next15(), alone.next15()); // (the second number, not the first again)
    screen.seed(7);                             // (a seed is for every holder)
    alone.seed(7);
    EXPECT_EQ(game.next15(), alone.next15());
    EXPECT_FALSE(starspeed::core::shared_rng(7).same_stream(game));
}
