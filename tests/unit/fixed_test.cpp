#include "core/angle.h"
#include "core/fixed.h"

#include <gtest/gtest.h>

using namespace starspeed::core;

TEST(fixed, multiplies_with_floor_rounding) {
    // 0.5 * 0.5 = 0.25 in Q15
    EXPECT_EQ((q15::from_raw(0x4000) * q15::from_raw(0x4000)).raw(), 0x2000);
    // -1 raw * 1 raw: product -1, floor(-1 / 2^15) = -1 (toward -inf)
    EXPECT_EQ((q15::from_raw(-1) * q15::from_raw(1)).raw(), -1);
}

TEST(fixed, divides_truncating_toward_zero) {
    // 0.25 / 0.5 = 0.5 in Q14
    EXPECT_EQ((q14::from_raw(0x1000) / q14::from_raw(0x2000)).raw(), 0x2000);
    EXPECT_EQ((q14::from_raw(-1) / q14::from_raw(0x4000)).raw(), -1);
}

TEST(fixed, adds_with_wrap) {
    EXPECT_EQ((q15::from_raw(0x7FFF) + q15::from_raw(1)).raw(), -32768);
}

TEST(fixed, converts_whole_numbers_and_doubles) {
    EXPECT_EQ(q16_16::from_int(3).raw(), 3 << 16);
    EXPECT_DOUBLE_EQ(q14::from_raw(0x2000).to_double(), 0.5);
}

TEST(angle16, wraps_around_full_circle) {
    EXPECT_EQ((angle16::from_raw(0xC000) + angle16::from_raw(0x4000)).raw(), 0);
    EXPECT_EQ((angle16::from_raw(0) - angle16::from_raw(1)).raw(), 0xFFFF);
}

TEST(angle16, signed_view_is_shortest_way_round) {
    EXPECT_EQ(angle16::from_raw(0xC000).signed_raw(), -0x4000);
}

TEST(angle16, converts_radians) {
    EXPECT_EQ(angle16::from_radians(std::numbers::pi / 2).raw(), 0x4000);
    EXPECT_EQ(angle16::from_radians(-std::numbers::pi / 2).raw(), 0xC000);
}
