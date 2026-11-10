#include "content/convert.h"
#include "platform/codes.h"

#include <gtest/gtest.h>

using namespace starspeed;

TEST(make_code, lowercases_and_replaces_separators) {
    EXPECT_EQ(platform::make_code("key", "Left Shift"), "key:left_shift");
    EXPECT_EQ(platform::make_code("key", "Space"), "key:space");
    EXPECT_EQ(platform::make_code("pad", "dpad_up"), "pad:dpad_up");
    EXPECT_EQ(platform::make_code("key", "Keypad-5"), "key:keypad_5");
}

TEST(to_rgba, expands_indexed_with_own_palette) {
    content::image i;
    i.width = 2;
    i.height = 1;
    i.pixels = {0, 3};
    content::palette p;
    p.colors[3] = {10, 20, 30};
    i.pal = p;
    auto out = content::to_rgba(i);
    ASSERT_TRUE(out);
    EXPECT_EQ(out->format, content::pixel_format::rgba8);
    EXPECT_EQ(out->pixels, (std::vector<std::uint8_t>{0, 0, 0, 255, 10, 20, 30, 255}));
}

TEST(to_rgba, uses_fallback_palette_and_reports_missing) {
    content::image i;
    i.width = 1;
    i.height = 1;
    i.pixels = {1};
    EXPECT_FALSE(content::to_rgba(i));
    content::palette fb;
    fb.colors[1] = {1, 2, 3};
    auto out = content::to_rgba(i, &fb);
    ASSERT_TRUE(out);
    EXPECT_EQ(out->pixels, (std::vector<std::uint8_t>{1, 2, 3, 255}));
}

TEST(to_rgba, passes_rgba_through_and_rejects_bad_sizes) {
    content::image i;
    i.width = 1;
    i.height = 1;
    i.format = content::pixel_format::rgba8;
    i.pixels = {9, 8, 7, 6};
    EXPECT_EQ(content::to_rgba(i)->pixels, i.pixels);
    i.pixels.pop_back();
    EXPECT_FALSE(content::to_rgba(i));
}
