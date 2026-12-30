// What the default pages are drawn with (games/common/screens/page_draw.h) and the pictures built
// into the program for them (games/common/art).
#include "games/common/art/builtin_art.h"
#include "games/common/screens/page_draw.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <string>
#include <utility>

using namespace starspeed;
using namespace starspeed::games;

namespace {

/// A picture of `w` by `h` pixels in full colour, its left half one colour and its right another.
content::image halves(int w, int h) {
    content::image out;
    out.width = w, out.height = h;
    out.format = content::pixel_format::rgba8;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (const int v : {x < w / 2 ? 255 : 0, 0, x < w / 2 ? 0 : 255, 255})
                out.pixels.push_back(static_cast<std::uint8_t>(v));
    return out;
}

} // namespace

TEST(builtin_art, every_picture_the_pages_name_is_there_in_full_colour) {
    std::vector<std::string> names;
    for (const char* good :
         {"books",   "bottle", "bread",   "bucket", "canvas", "cheese", "chest",
          "coins",   "crate",  "crystal", "fish",   "fuel",   "hammer", "lantern",
          "letters", "oil",    "part",    "planks", "rope",   "stone",  "tar"})
        names.push_back(std::string("goods/") + good);
    for (int i = 0; i < art::builtin_planets; ++i)
        names.push_back("planets/" + std::to_string(i));
    for (const char* mark :
         {"talk", "trade", "mine", "fly", "ship", "leave", "other", "frame", "divider"})
        names.push_back(std::string("marks/") + mark);
    for (const auto& name : names) {
        const auto* picture = art::builtin_picture(name);
        ASSERT_NE(picture, nullptr) << name;
        EXPECT_EQ(picture->format, content::pixel_format::rgba8) << name;
        EXPECT_GT(picture->width, 8) << name;
        EXPECT_EQ(picture->pixels.size(),
                  static_cast<std::size_t>(picture->width) * picture->height * 4)
            << name;
        EXPECT_EQ(art::builtin_picture(name), picture) << name << " was read twice";
    }
    EXPECT_EQ(art::builtin_picture("goods/nothing"), nullptr);
    EXPECT_TRUE(art::builtin_file("goods/nothing.png").empty());
}

TEST(page_draw, a_picture_is_fitted_in_proportion_or_fills_its_place) {
    using fit = screens::picture_look::fit;
    const auto picture = halves(40, 20);
    const auto clear_at = [](const content::image& p, int x, int y) {
        return p.pixels[static_cast<std::size_t>((y * p.width + x) * 4 + 3)] == 0;
    };
    const auto inside = screens::scaled_picture(picture, {0, 0, 40, 20}, 20, 20, fit::inside);
    ASSERT_EQ(inside.width, 20);
    EXPECT_TRUE(clear_at(inside, 10, 1)) << "above a wide picture in a square place";
    EXPECT_FALSE(clear_at(inside, 10, 10));
    const auto cover = screens::scaled_picture(picture, {0, 0, 40, 20}, 20, 20, fit::cover);
    for (const auto& [x, y] :
         {std::pair{0, 0}, std::pair{19, 0}, std::pair{0, 19}, std::pair{19, 19}})
        EXPECT_FALSE(clear_at(cover, x, y));
}

TEST(page_draw, a_picture_is_made_once_for_each_place_and_look) {
    const auto picture = halves(16, 16);
    screens::kept_pictures kept;
    render::two_plane_renderer r;
    for (int i = 0; i < 3; ++i)
        kept.draw(r, picture, {10, 10, 32, 32});
    EXPECT_EQ(kept.count(), 1u);
    screens::picture_look mirrored;
    mirrored.mirrored = true;
    kept.draw(r, picture, {50, 10, 32, 32}, mirrored);
    kept.draw(r, picture, {10, 10, 20, 20});
    EXPECT_EQ(kept.count(), 3u);
    const auto other = halves(8, 8);
    kept.draw(r, other, {10, 10, 32, 32});
    kept.keep_only(std::vector<const content::image*>{&other});
    EXPECT_EQ(kept.count(), 1u) << "only what was made of the picture that is still there stays";
    kept.clear();
    EXPECT_EQ(kept.count(), 0u);
}

TEST(page_draw, a_page_of_256_colours_shows_a_picture_and_its_mirror_image) {
    const auto picture = halves(16, 16);
    screens::kept_pictures kept;
    render::indexed_renderer r;
    const auto theme = screens::install_page_palette(r, {});
    EXPECT_FALSE(theme.empty());
    kept.draw(r, picture, {0, 0, 16, 16});
    screens::picture_look mirrored;
    mirrored.mirrored = true;
    kept.draw(r, picture, {20, 0, 16, 16}, mirrored);
    const auto colour = [&](int x) { return r.palette().colors[r.get_pixel(0, x, 8)]; };
    EXPECT_GT(colour(2).r, colour(2).b);
    EXPECT_GT(colour(13).b, colour(13).r);
    EXPECT_GT(colour(22).b, colour(22).r);
    EXPECT_GT(colour(33).r, colour(33).b);
}

TEST(page_draw, words_are_cut_at_a_letter_and_the_last_line_says_that_there_is_more) {
    content::font font;
    font.first_char = 32, font.glyph_count = 224, font.height = 8, font.fixed_width = 6;
    font.glyphs.assign(224, std::vector<std::uint8_t>(8, 0xF8));
    render::indexed_renderer r;
    const std::string name = "Caf\xC3\xA9 \xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9";
    EXPECT_EQ(screens::cut_words(r, font, name, 1000), name);
    for (int room = r.text_width(font, "..."); room < r.text_width(font, name); ++room) {
        const auto cut = screens::cut_words(r, font, name, room);
        EXPECT_LE(r.text_width(font, cut), room);
        ASSERT_TRUE(cut.ends_with("..."));
        const auto kept = cut.substr(0, cut.size() - 3);
        EXPECT_TRUE(name.starts_with(kept));
        EXPECT_TRUE(kept.size() == name.size() ||
                    (static_cast<unsigned char>(name[kept.size()]) & 0xC0) != 0x80)
            << "a letter was cut in two at " << room;
    }
    const std::string words = "one two three four five six";
    EXPECT_EQ(screens::wrap_to(r, font, words, 60, 9).size(), 3u);
    const auto two = screens::wrap_to(r, font, words, 60, 2);
    ASSERT_EQ(two.size(), 2u);
    EXPECT_TRUE(two[1].ends_with("...")) << two[1];
    EXPECT_LE(r.text_width(font, two[1]), 60);
}

TEST(page_draw, entry_0_of_a_palette_picture_is_clear_where_it_is_asked_for) {
    // A good drawn on a palette, its ground entry 0 (black in the palette, as a PNG has it).
    content::image picture;
    picture.width = 16, picture.height = 16;
    picture.pixels.assign(256, 0);
    for (int y = 4; y < 12; ++y)
        for (int x = 4; x < 12; ++x)
            picture.pixels[static_cast<std::size_t>(y * 16 + x)] = 5;
    picture.pal = content::palette{};
    picture.pal->colors[5] = {250, 20, 20};
    EXPECT_EQ(screens::in_full_colour(picture).pixels[3], 255);
    EXPECT_EQ(screens::in_full_colour(picture, true).pixels[3], 0);
    EXPECT_EQ(screens::in_full_colour(picture, true).pixels[(8 * 16 + 8) * 4 + 3], 255);
    render::indexed_renderer r;
    screens::install_page_palette(r, {});
    r.clear(0, 200);
    screens::kept_pictures kept;
    screens::picture_look look;
    look.clear_first = true;
    kept.draw(r, picture, {0, 0, 16, 16}, look);
    EXPECT_EQ(r.get_pixel(0, 1, 1), 200) << "the ground of the page shows round it";
    EXPECT_NE(r.get_pixel(0, 8, 8), 200);
    kept.draw(r, picture, {20, 0, 16, 16});
    EXPECT_NE(r.get_pixel(0, 21, 1), 200) << "a picture that fills its place keeps its entry 0";
}
