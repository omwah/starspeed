#include "content/content.h"

#include <gtest/gtest.h>

using namespace starspeed::content;

TEST(palette, scales_vga_six_bit_to_eight_bit) {
    EXPECT_EQ(palette::from_vga6(0, 0, 0), (rgb{0, 0, 0}));
    EXPECT_EQ(palette::from_vga6(63, 63, 63), (rgb{255, 255, 255}));
    EXPECT_EQ(palette::from_vga6(32, 1, 62), (rgb{130, 4, 251}));
}

TEST(image, validates_pixel_count) {
    image i;
    i.width = 4;
    i.height = 2;
    i.pixels.resize(8);
    EXPECT_TRUE(i.valid());
    i.format = pixel_format::rgba8;
    EXPECT_FALSE(i.valid());
    i.pixels.resize(32);
    EXPECT_TRUE(i.valid());
}

TEST(string_table, finds_merges_and_shows_missing_ids) {
    string_table a, b;
    a.set("greeting", "Hello");
    a.set("bye", "Bye");
    b.set("greeting", "Ahoy");
    a.merge(b);
    EXPECT_EQ(a.get("greeting"), "Ahoy");
    EXPECT_EQ(a.get("bye"), "Bye");
    EXPECT_EQ(a.get("missing"), "missing");
    EXPECT_EQ(a.find("missing"), nullptr);
    EXPECT_EQ(a.size(), 2u);
}
