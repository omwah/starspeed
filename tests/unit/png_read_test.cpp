// Reading PNG files of a pack.
#include "formats/modern/png.h"
#include "wide/formats/png_read.h"

#include <gtest/gtest.h>
#include <lodepng.h>
#include <vector>

namespace {

using namespace starspeed;

/// A picture of four pixels in a row whose indices are 0, 1, 2, 1; entries 1 and 2 are the same
/// colour.
content::image two_entries_one_colour() {
    content::image img;
    img.width = 4;
    img.height = 1;
    img.pixels = {0, 1, 2, 1};
    content::palette pal;
    pal.colors[0] = {10, 20, 30};
    pal.colors[1] = {200, 100, 50};
    pal.colors[2] = {200, 100, 50};
    img.pal = pal;
    return img;
}

} // namespace

TEST(png_read, keeps_a_pictures_indices_and_palette_so_that_a_colour_given_twice_is_two_entries) {
    const auto file = formats::encode_png(two_entries_one_colour());
    ASSERT_TRUE(file);
    auto loaded = formats::decode_png(*file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_EQ(loaded->format, content::pixel_format::indexed8);
    EXPECT_EQ(loaded->pixels, (std::vector<std::uint8_t>{0, 1, 2, 1}));
    ASSERT_TRUE(loaded->pal);
    EXPECT_EQ(loaded->pal->colors[1], loaded->pal->colors[2]);

    // One entry changed: only the pixels that name it change, though entry 2 has the same colour.
    const auto shown = [](const content::image& img, int x) {
        return img.pal->colors[img.pixels[x]];
    };
    const auto before =
        std::vector{shown(*loaded, 0), shown(*loaded, 1), shown(*loaded, 2), shown(*loaded, 3)};
    loaded->pal->colors[1] = {0, 255, 0};
    EXPECT_EQ(shown(*loaded, 0), before[0]);
    EXPECT_NE(shown(*loaded, 1), before[1]);
    EXPECT_EQ(shown(*loaded, 2), before[2]);
    EXPECT_NE(shown(*loaded, 3), before[3]);
}

TEST(png_read, unpacks_palettes_of_fewer_bits_to_indices) {
    for (const unsigned depth : {1u, 2u, 4u}) {
        const unsigned count = 1u << depth;
        // The encoder takes a byte for each pixel and packs them as the file's depth says.
        lodepng::State state;
        state.info_raw.colortype = LCT_PALETTE;
        state.info_raw.bitdepth = 8;
        state.info_png.color.colortype = LCT_PALETTE;
        state.info_png.color.bitdepth = depth;
        state.encoder.auto_convert = 0;
        for (unsigned i = 0; i < count; ++i) {
            lodepng_palette_add(&state.info_raw, static_cast<unsigned char>(i * 10), 0, 0, 255);
            lodepng_palette_add(&state.info_png.color, static_cast<unsigned char>(i * 10), 0, 0,
                                255);
        }
        // Seven pixels a row, so that a row ends in the middle of a byte.
        const unsigned width = 7, height = 2;
        std::vector<unsigned char> packed;
        std::vector<std::uint8_t> want;
        for (unsigned y = 0; y < height; ++y)
            for (unsigned x = 0; x < width; ++x) {
                const unsigned value = (x + y * 3) % count;
                want.push_back(static_cast<std::uint8_t>(value));
                packed.push_back(static_cast<unsigned char>(value));
            }
        std::vector<unsigned char> file;
        ASSERT_EQ(lodepng::encode(file, packed, width, height, state), 0u);
        auto loaded = formats::decode_png(file);
        ASSERT_TRUE(loaded) << loaded.error().message;
        EXPECT_EQ(loaded->pixels, want) << depth << " bits";
        ASSERT_TRUE(loaded->pal);
        EXPECT_EQ(loaded->pal->colors[count - 1].r, (count - 1) * 10);
    }
}

TEST(png_read, reads_a_colour_picture_as_rgba_and_a_grey_one_as_values) {
    content::image rgba;
    rgba.width = 2;
    rgba.height = 1;
    rgba.format = content::pixel_format::rgba8;
    rgba.pixels = {1, 2, 3, 255, 4, 5, 6, 128};
    auto file = formats::encode_png(rgba);
    ASSERT_TRUE(file);
    auto loaded = formats::decode_png(*file);
    ASSERT_TRUE(loaded);
    EXPECT_EQ(loaded->format, content::pixel_format::rgba8);
    EXPECT_EQ(loaded->pixels, rgba.pixels);

    content::image grey;
    grey.width = 3;
    grey.height = 1;
    grey.pixels = {0, 128, 255};
    file = formats::encode_png(grey);
    ASSERT_TRUE(file);
    loaded = formats::decode_png(*file);
    ASSERT_TRUE(loaded);
    EXPECT_EQ(loaded->format, content::pixel_format::indexed8);
    EXPECT_FALSE(loaded->pal);
    EXPECT_EQ(loaded->pixels, grey.pixels);
}

TEST(png_read, refuses_what_is_no_png_or_cut_short) {
    EXPECT_FALSE(formats::decode_png(std::vector<std::uint8_t>{}));
    EXPECT_FALSE(formats::decode_png(std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10}));
    const auto file = formats::encode_png(two_entries_one_colour());
    ASSERT_TRUE(file);
    auto cut = *file;
    cut.resize(cut.size() / 2);
    EXPECT_FALSE(formats::decode_png(cut));
}

TEST(png_read, refuses_a_picture_larger_than_the_game_reads_before_making_its_pixels) {
    // A file that is only a header, claiming 16384 by 16384 (more than 64 million pixels).
    std::vector<std::uint8_t> file = {0x89, 'P', 'N',  'G', 0x0D, 0x0A, 0x1A, 0x0A, 0,    0,
                                      0,    13,  'I',  'H', 'D',  'R',  0,    0,    0x40, 0,
                                      0,    0,   0x40, 0,   8,    6,    0,    0,    0};
    file.insert(file.end(), {0, 0, 0, 0}); // (the checksum is not looked at before the size)
    const auto result = formats::decode_png(file);
    ASSERT_FALSE(result);
}

TEST(png_read, the_top_of_a_picture_is_the_first_rows_of_the_whole_whatever_filters_it_has) {
    constexpr unsigned w = 53, h = 40;
    std::vector<unsigned char> rgba(std::size_t{w} * h * 4);
    unsigned noise = 7;
    for (std::size_t i = 0; i < rgba.size(); ++i) {
        noise = noise * 1103515245u + 12345u;
        rgba[i] = static_cast<unsigned char>(i / 9 + ((noise >> 16) & 7u));
    }
    for (const auto colour : {LCT_RGBA, LCT_RGB, LCT_PALETTE, LCT_GREY}) {
        for (const auto filter : {LFS_ZERO, LFS_ONE, LFS_TWO, LFS_THREE, LFS_FOUR, LFS_MINSUM}) {
            lodepng::State state;
            state.info_raw.colortype = colour;
            state.info_raw.bitdepth = 8;
            state.info_png.color.colortype = colour;
            state.info_png.color.bitdepth = 8;
            state.encoder.auto_convert = 0;
            state.encoder.filter_strategy = filter;
            state.encoder.filter_palette_zero = 0;
            if (colour == LCT_PALETTE)
                for (int i = 0; i < 256; ++i)
                    for (auto* mode : {&state.info_raw, &state.info_png.color})
                        lodepng_palette_add(mode, static_cast<unsigned char>(i),
                                            static_cast<unsigned char>(255 - i), 9, 255);
            std::vector<unsigned char> file;
            ASSERT_EQ(lodepng::encode(file, rgba, w, h, state), 0u);
            const auto all = formats::decode_png(file);
            ASSERT_TRUE(all) << all.error().message;
            const auto top = formats::decode_png_top(file, 11);
            ASSERT_TRUE(top) << top.error().message;
            EXPECT_EQ(top->width, all->width);
            EXPECT_EQ(top->height, 11);
            EXPECT_EQ(top->format, all->format);
            EXPECT_EQ(top->pal.has_value(), all->pal.has_value());
            const auto size = all->pixels.size() / h * 11;
            EXPECT_EQ(top->pixels, std::vector<std::uint8_t>(all->pixels.begin(),
                                                             all->pixels.begin() +
                                                                 static_cast<std::ptrdiff_t>(size)))
                << "colour " << colour << ", filter " << filter;
            // All the rows, or more than there are, or a file cut short.
            EXPECT_EQ(formats::decode_png_top(file, 400)->pixels, all->pixels);
            EXPECT_FALSE(formats::decode_png_top(std::span(file).first(60), 11));
        }
    }
}

TEST(png_read, tells_of_a_picture_without_unpacking_it_what_unpacking_gives) {
    auto colour = two_entries_one_colour();
    colour.format = content::pixel_format::rgba8;
    colour.pal.reset();
    colour.pixels.assign(16, 90);
    auto grey = two_entries_one_colour();
    grey.pal.reset();
    for (const auto& picture : {two_entries_one_colour(), grey, colour}) {
        const auto file = formats::encode_png(picture);
        ASSERT_TRUE(file);
        const auto told = formats::describe_png(*file), whole = formats::decode_png(*file);
        ASSERT_TRUE(told && whole);
        EXPECT_EQ(std::pair(told->width, told->height), std::pair(whole->width, whole->height));
        EXPECT_EQ(told->format, whole->format);
        ASSERT_EQ(told->pal.has_value(), whole->pal.has_value());
        if (told->pal) {
            EXPECT_EQ(told->pal->colors, whole->pal->colors);
        }
        // (A file cut short anywhere is found out without its pixels, too.)
        for (std::size_t size = 0; size < file->size(); ++size)
            EXPECT_FALSE(formats::describe_png(std::span(*file).first(size))) << size;
    }
}
