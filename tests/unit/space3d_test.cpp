#include "games/common/space3d/trig.h"

#include <cmath>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed::games::space3d;

namespace {

// Synthetic tables with the original's layout (not its values): a quarter-wave sine, an arctangent
// table and the length-ratio tables, built from the formulas they approximate.
std::vector<std::uint8_t> make_tables() {
    std::vector<std::uint8_t> t(0x3C00, 0);
    auto put = [&](std::size_t at, int v) {
        t[at] = static_cast<std::uint8_t>(v);
        t[at + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    const double pi = 3.14159265358979;
    for (int i = 0; i < 2048; ++i) // indexed by angle bits 2..11, two bytes per entry
        put(static_cast<std::size_t>(i) * 2,
            static_cast<int>(std::lround(32767 * std::sin((i + 0.5) / 2048 * pi / 2))));
    for (int i = 0; i < 2048; ++i) // arctangent of the ratio i/2048 as a fraction of a turn
        put(0x1000 + static_cast<std::size_t>(i) * 2,
            static_cast<int>(std::lround(std::atan(i / 2048.0) / (2 * pi) * 65536)));
    for (int i = 0; i < 256; ++i) // sqrt(1 + r^2) - 1 as a 16-bit fraction
        put(0x3000 + static_cast<std::size_t>(i) * 2,
            static_cast<int>(std::lround((std::sqrt(1 + (i / 256.0) * (i / 256.0)) - 1) * 65536)));
    put(0x3200, static_cast<int>(std::lround((std::sqrt(2.0) - 1) * 65536)));
    return t;
}

trig make_trig() {
    std::array<std::uint16_t, 16> octants{};
    return trig(make_tables(), octants);
}

} // namespace

TEST(trig, sine_and_cosine_follow_the_quarter_wave_symmetries) {
    const auto t = make_trig();
    EXPECT_NEAR(t.sin(0x4000), 32767, 40);
    EXPECT_NEAR(t.cos(0), 32767, 40);
    EXPECT_NEAR(t.sin(0xC000), -32767, 40);
    EXPECT_NEAR(t.cos(0x8000), -32767, 40);
    EXPECT_NEAR(t.sin(0), 0, 40);
    for (std::uint32_t a = 0; a < 0x10000; a += 257) {
        EXPECT_EQ(t.sin(static_cast<std::uint16_t>(a + 0x8000)),
                  -t.sin(static_cast<std::uint16_t>(a)));
        EXPECT_EQ(t.cos(static_cast<std::uint16_t>(a)),
                  t.sin(static_cast<std::uint16_t>(a + 0x4000)));
    }
}

TEST(trig, scaling_by_sine_and_cosine_is_the_product_in_q15) {
    const auto t = make_trig();
    EXPECT_NEAR(t.scaled_sin(1000, 0x4000), 1000, 2);
    EXPECT_NEAR(t.scaled_cos(1000, 0x8000), -1000, 2);
    EXPECT_NEAR(t.scaled_sin(1000, 0x2000), 707, 3);
}

TEST(trig, lengths_approximate_the_euclidean_length) {
    const auto t = make_trig();
    EXPECT_NEAR(t.length2(300, 400), 500, 6);
    EXPECT_NEAR(t.length2(-300, 400), 500, 6);
    EXPECT_NEAR(t.length2(100, 100), 141, 3);
    EXPECT_EQ(t.length2(0, 250), 250);
    EXPECT_NEAR(t.length3(100, 200, 300), 374, 8);
}

TEST(trig, the_table_block_must_be_long_enough) {
    std::array<std::uint16_t, 16> octants{};
    EXPECT_THROW(trig(std::vector<std::uint8_t>(100), octants), std::invalid_argument);
}

#include "games/common/space3d/matrix.h"

TEST(matrix, the_identity_leaves_vectors_and_matrices_unchanged_to_within_rounding) {
    const mat3 identity{{{32767, 0, 0}, {0, 32767, 0}, {0, 0, 32767}}};
    const vec3 v{1000, -2000, 3000};
    const auto r = transform(v, identity);
    for (int i = 0; i < 3; ++i)
        EXPECT_NEAR(r[i], v[i], 1);
    const mat3 m{{{100, 200, 300}, {400, 500, 600}, {700, 800, 900}}};
    const auto p = multiply(m, identity);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            EXPECT_NEAR(p[i][j], m[i][j], 1);
}

TEST(matrix, transposing_twice_returns_the_matrix) {
    const mat3 m{{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}}};
    EXPECT_EQ(transpose(transpose(m)), m);
    EXPECT_EQ(transpose(m)[0][1], 4);
}
