#include "core/sim_clock.h"

#include <gtest/gtest.h>

#include <stdexcept>

using namespace starspeed::core;
using namespace std::chrono_literals;

TEST(sim_clock, defaults_to_70_hz) {
    EXPECT_EQ(sim_clock{}.rate_hz(), 70);
}

TEST(sim_clock, rejects_non_positive_rate) {
    EXPECT_THROW(sim_clock{0}, std::invalid_argument);
    EXPECT_THROW(sim_clock{-5}, std::invalid_argument);
}

TEST(sim_clock, original_frames_are_exact_at_70_hz) {
    const sim_clock clock;
    for (std::int64_t n = 0; n <= 1000; ++n) {
        EXPECT_EQ(clock.to_ticks(original_frames{n}), n);
    }
}

TEST(sim_clock, original_frames_scale_with_rate) {
    EXPECT_EQ(sim_clock{140}.to_ticks(original_frames{3}), 6);
    EXPECT_EQ(sim_clock{35}.to_ticks(original_frames{10}), 5);
}

TEST(sim_clock, nonzero_durations_last_at_least_one_tick) {
    EXPECT_EQ(sim_clock{10}.to_ticks(original_frames{1}), 1);
    EXPECT_EQ(sim_clock{10}.to_ticks(1ns), 1);
    EXPECT_EQ(sim_clock{10}.to_ticks(0ns), 0);
}

TEST(sim_clock, converts_wall_time) {
    EXPECT_EQ(sim_clock{}.to_ticks(1s), 70);
    EXPECT_EQ(sim_clock{60}.to_ticks(500ms), 30);
}

TEST(sim_clock, tick_length_at_70_hz) {
    EXPECT_EQ(sim_clock{}.tick_length().count(), 14'285'714);
}
