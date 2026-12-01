#include "games/common/flight/flight_math.h"
#include "games/common/space3d/computed_tables.h"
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

// ------------------------------------------------------------------------------ object renderer

#include "formats/original/model.h"
#include "games/common/space3d/object_renderer.h"

namespace {

// A catalog with one object: a triangle facing the camera, drawn with colour index 2.
std::vector<std::uint8_t> triangle_object() {
    std::vector<std::uint8_t> d;
    auto w16 = [&](int v) {
        d.push_back(static_cast<std::uint8_t>(v)), d.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    auto w32 = [&](std::int32_t v) { w16(v & 0xFFFF), w16((v >> 16) & 0xFFFF); };
    w16(1), w16(4);
    w16(0x8001), w16(8);
    w16(50), w16(1), w16(3), w16(1);
    w16(0), w16(0), w16(32), w32(-1000);
    d.push_back(3), d.push_back(0), d.push_back(1), d.push_back(2);
    w16(100), w16(0), w16(0);
    w16(0), w16(100), w16(0);
    w16(-100), w16(-100), w16(0);
    w16(3);
    w16(0 | 1 << 8), w16(1 | 2 << 8), w16(2 | 0 << 8);
    w16(static_cast<int>(d.size()) + 2);
    d.push_back(3), d.push_back(0), d.push_back(1), d.push_back(2), d.push_back(2);
    d.push_back(0xFF);
    return d;
}

} // namespace

TEST(object_renderer, draws_a_visible_triangle_and_nothing_when_it_is_behind_the_camera) {
    using namespace starspeed;
    const auto bytes = triangle_object();
    auto catalog = formats::parse_model_catalog(bytes);
    ASSERT_TRUE(catalog);
    auto tables = make_tables();
    std::array<std::uint16_t, 16> octants{};
    const trig t(tables, octants);
    object_renderer renderer(t);
    const mat3 identity{{{32767, 0, 0}, {0, 32767, 0}, {0, 0, 32767}}};
    std::array<std::uint8_t, 256> colours{};
    colours[2] = 0x20;
    renderer.set_view(identity, 0x80, true);
    renderer.set_window({0, 0, 319, 199, 159, 99});
    renderer.set_colours(colours);
    renderer.set_shading(false);
    std::vector<std::uint8_t> picture(320 * 200, 0);
    const std::vector<std::int16_t> anim(32);
    renderer.draw({picture.data(), 320}, catalog->objects[0], 0, 0, -400, identity, anim);
    const auto lit = std::count(picture.begin(), picture.end(), std::uint8_t{0});
    EXPECT_LT(lit, 320 * 200); // something was drawn...
    EXPECT_NE(std::count(picture.begin(), picture.end(), std::uint8_t{0x20}),
              0); // ...in the model's colour
    std::fill(picture.begin(), picture.end(), std::uint8_t{0});
    renderer.draw({picture.data(), 320}, catalog->objects[0], 0, 0, 400, identity,
                  anim); // behind the camera
    EXPECT_EQ(std::count(picture.begin(), picture.end(), std::uint8_t{0}), 320 * 200);
}

// Hyperspeed's build keeps only the high word of each product before summing, so it can come out
// one below Lightspeed's.
TEST(space3d_matrix, hyperspeed_rounds_each_product_before_summing) {
    using namespace starspeed::games::space3d;
    const mat3 identity{{{0x7FFF, 0, 0}, {0, 0x7FFF, 0}, {0, 0, 0x7FFF}}};
    const vec3 v{0x4000, 0x4000, 0x4000};
    EXPECT_EQ(transform(v, identity), (vec3{0x3FFF, 0x3FFF, 0x3FFF}));
    EXPECT_EQ(transform_later(v, identity), (vec3{0x3FFE, 0x3FFE, 0x3FFE}));
}

namespace {
trig computed_trig() {
    const auto made = computed_trig_tables();
    return trig(made.tables, made.octants);
}
} // namespace

TEST(computed_tables, sines_and_cosines_follow_the_circle) {
    const auto t = computed_trig();
    const double pi = 3.14159265358979323846;
    for (std::uint32_t a = 0; a < 0x10000; a += 37) {
        const double angle = a * 2 * pi / 65536;
        EXPECT_NEAR(t.sin(static_cast<std::uint16_t>(a)), 32767 * std::sin(angle), 40) << a;
        EXPECT_NEAR(t.cos(static_cast<std::uint16_t>(a)), 32767 * std::cos(angle), 40) << a;
    }
}

TEST(computed_tables, angles_of_vectors_follow_the_circle) {
    const auto t = computed_trig();
    const double pi = 3.14159265358979323846;
    for (int x = -300; x <= 300; x += 29)
        for (int y = -300; y <= 300; y += 31) {
            if (x == 0 && y == 0)
                continue;
            const double want = std::fmod(std::atan2(y, x) / (2 * pi) * 65536 + 65536, 65536);
            const double got = t.atan2(static_cast<std::int16_t>(y), static_cast<std::int16_t>(x));
            double gap = std::fabs(got - want);
            gap = std::min(gap, 65536 - gap);
            EXPECT_LT(gap, 40) << x << "," << y;
        }
}

TEST(computed_tables, lengths_approximate_the_euclidean_length) {
    const auto t = computed_trig();
    for (int a = -500; a <= 500; a += 53)
        for (int b = -500; b <= 500; b += 47) {
            const double want = std::sqrt(static_cast<double>(a * a + b * b));
            EXPECT_NEAR(t.length2(static_cast<std::int16_t>(a), static_cast<std::int16_t>(b)), want,
                        want * 0.01 + 2)
                << a << "," << b;
        }
}

TEST(computed_tables, the_flight_sine_follows_the_circle_and_wraps) {
    const starspeed::games::flight::flight_math math(computed_sine_table());
    const double pi = 3.14159265358979323846;
    for (std::uint32_t a = 0; a < 0x10000; a += 41)
        EXPECT_NEAR(math.sin(static_cast<std::uint16_t>(a)), 32767 * std::sin(a * 2 * pi / 65536),
                    12)
            << a;
    EXPECT_EQ(math.sin(0x4000), 32767);
    EXPECT_EQ(math.sin(0xC000), -32767);
    EXPECT_EQ(math.sin(0), 0);
}

TEST(computed_tables, are_the_same_each_time) {
    EXPECT_EQ(computed_trig_tables().tables, computed_trig_tables().tables);
    EXPECT_EQ(computed_sine_table(), computed_sine_table());
}
