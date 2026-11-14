#include "core/rng.h"
#include "games/common/flight/flight_math.h"
#include "games/common/opening/space_scene.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {
std::vector<std::uint8_t> sine_table() {
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i < flight::flight_math::table_entries; ++i) {
        const auto v = static_cast<std::int16_t>(std::lround(
            32767.0 * std::sin(2.0 * std::numbers::pi * static_cast<double>(i) / 256.0)));
        bytes.push_back(static_cast<std::uint8_t>(v & 0xFF));
        bytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    }
    return bytes;
}

struct fixture {
    flight::flight_math math{sine_table()};
    flight::starfield::tables tables{{44, 49, 53, 58, 63}, {}};
    core::msc_lcg rng{1};
    opening::space_scene::environment env() {
        opening::space_scene::environment e;
        e.math = &math, e.star_tables = &tables, e.rng = &rng;
        return e;
    }
    fixture() {
        for (std::size_t i = 0; i < tables.speeds.size(); ++i)
            tables.speeds[i] = static_cast<std::int16_t>(40 + 10 * i);
    }
};
} // namespace

TEST(opening_scene, the_clock_starts_after_a_long_first_frame_and_fifteen_short_ones) {
    fixture f;
    opening::space_scene scene(f.env());
    scene.begin();
    EXPECT_EQ(scene.clock, 0);
    // 20 + 15 * 4 = 80 ticks of the game's clock, which is five quarter seconds and five ticks over:
    // the next quarter second comes after eleven more.
    for (int frame = 0; frame < 2; ++frame) {
        scene.prepare();
        scene.advance();
    }
    EXPECT_EQ(scene.clock, 0);
    for (int frame = 0; frame < 1; ++frame) {
        scene.prepare();
        scene.advance();
    }
    EXPECT_EQ(scene.clock, 1) << "5 + 3 * 4 = 17 ticks passes 15";
}

TEST(opening_scene, a_frame_can_be_longer_than_the_last) {
    fixture f;
    opening::space_scene scene(f.env());
    scene.begin();
    scene.set_frame_timing(4, 15);
    scene.prepare();
    scene.advance();
    EXPECT_EQ(scene.clock, 1) << "a frame of fifteen ticks carries the clock over a quarter second";
}

TEST(opening_scene, the_models_are_told_the_lights_and_the_spin) {
    fixture f;
    opening::space_scene scene(f.env());
    scene.begin();
    scene.lights = {true, false, true};
    auto a = scene.animation();
    EXPECT_EQ(a[0], 0);
    EXPECT_EQ(a[1], 1);
    EXPECT_EQ(a[2], 0);
    EXPECT_EQ(a[3], 1);
    // Nothing has spun yet; a frame of four ticks turns the nine angles, the last the least.
    EXPECT_EQ(a[15], 0);
    scene.prepare();
    scene.advance();
    a = scene.animation();
    EXPECT_EQ(a[23], 4 * 0x80);
    EXPECT_EQ(a[22], 4 * 0x100);
    EXPECT_EQ(a[15], 4 * 0x480);
    // The angles from 24 on are the negatives of those before them, the fastest first.
    EXPECT_EQ(a[24], -a[23]);
    EXPECT_EQ(a[25], -a[22]);
    EXPECT_EQ(a[31], -a[16]);
}

TEST(opening_scene, the_first_craft_comes_in_head_on_and_turns_toward_the_marker) {
    fixture f;
    opening::space_scene scene(f.env());
    scene.begin();
    const auto& craft = scene.objects.objects[opening::space_scene::first];
    EXPECT_EQ(craft.damage_taken, 0) << "it is in sight";
    const auto start_y = craft.y;
    scene.prepare();
    scene.advance();
    EXPECT_LT(craft.y, start_y) << "it flies toward the camera";
    EXPECT_NE(craft.heading, 0x8000) << "and turns";
}
