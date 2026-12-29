// Reading PNG files of a pack.
#include "formats/modern/png.h"
#include "wide/formats/png_read.h"
#include "wide/formats/png_rows.h"

#include <algorithm>
#include <cstdint>
#include <gtest/gtest.h>
#include <lodepng.h>
#include <span>
#include <string_view>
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

/// The pixels of a file of 8 bits as the vendored reader gives them, as `decode_png` lays them out:
/// indices or values as they are, colours with an alpha.
std::vector<std::uint8_t> by_lodepng(const std::vector<unsigned char>& file) {
    lodepng::State state;
    state.decoder.color_convert = 0;
    unsigned w = 0, h = 0;
    std::vector<unsigned char> out;
    if (lodepng::decode(out, w, h, state, file) != 0)
        return {};
    if (state.info_png.color.colortype != LCT_RGB)
        return out;
    std::vector<std::uint8_t> wide;
    for (std::size_t i = 0; i < out.size(); i += 3)
        wide.insert(wide.end(), {out[i], out[i + 1], out[i + 2], 255});
    return wide;
}

/// The same file with its pixels' chunk in pieces of `size` bytes, as most programs write one.
std::vector<unsigned char> in_pieces(const std::vector<unsigned char>& file, std::size_t size) {
    std::vector<unsigned char> out(file.begin(), file.begin() + 8);
    const auto put = [&out](std::size_t n, const unsigned char* name, const unsigned char* data) {
        for (const int by : {24, 16, 8, 0})
            out.push_back(static_cast<unsigned char>(n >> by));
        out.insert(out.end(), name, name + 4);
        out.insert(out.end(), data, data + n);
        out.insert(out.end(), 4, 0);
        lodepng_chunk_generate_crc(out.data() + out.size() - n - 12);
    };
    for (const unsigned char* at = file.data() + 8; at < file.data() + file.size();
         at = lodepng_chunk_next_const(at, file.data() + file.size())) {
        const std::size_t n = lodepng_chunk_length(at);
        const auto* const data = lodepng_chunk_data_const(at);
        if (!lodepng_chunk_type_equals(at, "IDAT")) {
            out.insert(out.end(), at, at + n + 12);
            continue;
        }
        for (std::size_t i = 0; i < n; i += size)
            put(std::min(size, n - i), at + 4, data + i);
    }
    return out;
}

/// The rows `png_rows` gives of a file, one after another (none where it finds the file bad).
std::vector<std::uint8_t> by_rows(std::span<const std::uint8_t> file) {
    const auto rows = formats::png_rows::open(file);
    if (!rows)
        return {};
    std::vector<std::uint8_t> out;
    const auto line = static_cast<std::size_t>(rows->width()) *
                      (rows->format() == content::pixel_format::rgba8 ? 4 : 1);
    while (const auto* const row = rows->next())
        out.insert(out.end(), row, row + line);
    return rows->bad() ? std::vector<std::uint8_t>{} : out;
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
            EXPECT_EQ(all->pixels, by_lodepng(file))
                << "colour " << colour << ", filter " << filter;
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

TEST(png_read, the_rows_of_a_large_file_are_the_whole_pictures_however_it_is_packed_and_cut) {
    // (Larger than what is held of it at a time; parts that repeat from far back, and noise.)
    constexpr unsigned w = 301, h = 400;
    std::vector<unsigned char> rgba(std::size_t{w} * h * 4);
    unsigned noise = 5;
    for (std::size_t i = 0; i < rgba.size(); ++i) {
        noise = noise * 1103515245u + 12345u;
        const bool still = (i / 9000) % 3 == 0;
        rgba[i] = still ? 0
                  : i >= 30000 && (i / 5000) % 2 == 0
                      ? rgba[i - 30000]
                      : static_cast<unsigned char>((noise >> 16) & ((i / 700) % 2 == 0 ? 3 : 255));
    }
    for (const unsigned kind : {0u, 1u, 2u}) {
        lodepng::State state;
        state.encoder.auto_convert = 0;
        state.encoder.zlibsettings.btype = kind;
        state.encoder.zlibsettings.windowsize = 32768;
        std::vector<unsigned char> file;
        ASSERT_EQ(lodepng::encode(file, rgba, w, h, state), 0u);
        EXPECT_TRUE(by_rows(file) == rgba) << "blocks of kind " << kind;
        for (const std::size_t size : {std::size_t{1}, std::size_t{7}, std::size_t{8192}})
            EXPECT_TRUE(by_rows(in_pieces(file, size)) == rgba)
                << "blocks of kind " << kind << ", in pieces of " << size;
    }
}

TEST(png_read, a_palette_that_is_damaged_is_refused_though_the_pixels_are_whole) {
    const auto file = formats::encode_png(two_entries_one_colour());
    ASSERT_TRUE(file);
    std::vector<std::uint8_t> changed(file->begin(), file->end());
    ASSERT_TRUE(formats::decode_png(changed));
    const std::string_view name = "PLTE";
    const auto at = std::search(changed.begin(), changed.end(), name.begin(), name.end());
    ASSERT_TRUE(at != changed.end());
    at[5] = static_cast<std::uint8_t>(at[5] ^ 1);
    EXPECT_FALSE(formats::png_rows::open(changed));
    EXPECT_FALSE(formats::decode_png(changed));
    EXPECT_FALSE(formats::decode_png_top(changed, 1));
}

TEST(png_read, no_row_is_given_of_a_file_whose_pixels_are_damaged_anywhere) {
    // (Pixels that are packed as they are: every row but one would be had from the damaged file.)
    std::vector<unsigned char> rgba(std::size_t{20} * 20 * 4, 7), file;
    lodepng::State state;
    state.encoder.auto_convert = 0;
    state.encoder.zlibsettings.btype = 0;
    ASSERT_EQ(lodepng::encode(file, rgba, 20, 20, state), 0u);
    ASSERT_TRUE(formats::png_rows::open(file));
    file[file.size() - 40] ^= 1;
    EXPECT_FALSE(formats::png_rows::open(file));
    EXPECT_FALSE(formats::decode_png(file));
}

TEST(png_read, a_file_that_is_damaged_is_found_bad_or_gives_what_it_held) {
    constexpr unsigned w = 40, h = 30;
    std::vector<unsigned char> rgba(std::size_t{w} * h * 4);
    for (std::size_t i = 0; i < rgba.size(); ++i)
        rgba[i] = static_cast<unsigned char>(i * i / 77);
    std::vector<unsigned char> file;
    ASSERT_EQ(lodepng::encode(file, rgba, w, h), 0u);
    ASSERT_TRUE(by_rows(file) == rgba);
    for (std::size_t i = 0; i < file.size(); ++i) {
        const auto cut = std::span(file).first(i);
        EXPECT_FALSE(formats::decode_png(cut)) << "cut short at " << i;
        // (From the first chunk after the header on: a changed header is another picture's.)
        if (i < 33)
            continue;
        for (const unsigned char by : {1, 16, 128}) {
            auto changed = file;
            changed[i] = static_cast<unsigned char>(changed[i] ^ by);
            const auto had = by_rows(changed);
            EXPECT_TRUE(had.empty() || had == rgba) << "byte " << i << " changed by " << int{by};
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
