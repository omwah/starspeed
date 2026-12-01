#include "core/wrap.h"

#include <gtest/gtest.h>

using namespace starspeed::core;

TEST(wrap, wraps_signed_overflow_like_twos_complement) {
    EXPECT_EQ((wrap_i16(32767) + wrap_i16(1)).value(), -32768);
    EXPECT_EQ((wrap_i16(-32768) - wrap_i16(1)).value(), 32767);
    EXPECT_EQ((-wrap_i16(-32768)).value(), -32768);
}

TEST(wrap, multiplies_modulo_width) {
    EXPECT_EQ((wrap_i16(300) * wrap_i16(300)).value(), static_cast<std::int16_t>(90000));
    EXPECT_EQ((wrap_u16(0xFFFF) * wrap_u16(0xFFFF)).value(), 1);
}

// (A constant expression admits no undefined behaviour: these do not compile where the product
// overflows.)
static_assert((wrap_u16(0xFFFF) * wrap_u16(0xFFFF)).value() == 1);
static_assert((wrap_i16(-1) * wrap_i16(-1)).value() == 1);
static_assert((wrap_i16(-32768) * wrap_i16(-32768)).value() == 0);
static_assert((wrap_i32(std::int32_t{-2147483647 - 1}) * wrap_i32(-1)).value() == -2147483647 - 1);

TEST(wrap, converts_by_truncation) {
    EXPECT_EQ(wrap_i16(0x12345).value(), 0x2345);
    EXPECT_EQ(wrap_u16(-1).value(), 0xFFFF);
}

TEST(wrap, orders_by_value) {
    EXPECT_LT(wrap_i16(-1), wrap_i16(0));
}
