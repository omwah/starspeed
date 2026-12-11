// The body font of The Long Ebb on the screens drawn 2 pixels to a unit (the menus, the words of
// the title, the pause and settings pages): the font has a finer finish, the same letters at twice
// the size on twice the measures, which the renderer draws a pixel to a pixel, so that the edges
// of the letters are as smooth as the picture and not shaded in blocks of 2 by 2 pixels. The
// screens lay their text out as they did: the finish measures as the font does.
#include "games/long_ebb/tests/long_ebb_play.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <cstddef>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// Text in grey 230 on a field of grey 30, on a picture of `per_unit` pixels to a unit.
content::image text_at(const content::font& font, int per_unit, const std::string& text) {
    render::two_plane_renderer r(per_unit);
    std::vector<content::rgb> colours(256);
    for (std::size_t i = 0; i < 256; ++i)
        colours[i] = {static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i),
                      static_cast<std::uint8_t>(i)};
    r.set_palette(0, colours);
    r.begin_frame({80, 40});
    r.clear(0, 30);
    render::text_style style;
    style.fg = 230;
    r.draw_text(render::view{}, font, style, 4, 2, text);
    return r.screen_image();
}

/// The 2 by 2 blocks of a picture (aligned to its corner, within the rectangle) that are not one
/// colour: where the picture has detail finer than a unit of 2 pixels.
int split_blocks(const content::image& image, int x0, int y0, int x1, int y1) {
    const auto at = [&](int x, int y) {
        const auto i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                        static_cast<std::size_t>(x)) *
                       4;
        return std::vector<std::uint8_t>(image.pixels.begin() + static_cast<std::ptrdiff_t>(i),
                                         image.pixels.begin() + static_cast<std::ptrdiff_t>(i) + 4);
    };
    int split = 0;
    for (int y = y0; y + 1 < y1; y += 2)
        for (int x = x0; x + 1 < x1; x += 2) {
            const auto a = at(x, y);
            split += a != at(x + 1, y) || a != at(x, y + 1) || a != at(x + 1, y + 1);
        }
    return split;
}

} // namespace

TEST(long_ebb_fine_text, the_body_font_has_a_finish_that_measures_as_it_does) {
    long_ebb_run run(fresh_dir("starspeed_long_ebb_fine_text_measures"));
    ASSERT_TRUE(run.start());
    const content::font& font = run.game->font();
    ASSERT_EQ(font.detail, 1) << "the body font is the one the 1920 by 1080 screens draw a pixel to a pixel";
    ASSERT_TRUE(font.fine) << "no finer finish: the 960 by 540 screens draw the font in blocks";
    const content::font& fine = *font.fine;
    EXPECT_EQ(fine.detail, 2);
    EXPECT_TRUE(fine.soft());
    EXPECT_FALSE(fine.fine) << "a finish has no finish of its own";
    EXPECT_EQ(fine.rows(), font.rows() * 2);
    ASSERT_EQ(fine.widths.size(), font.widths.size());
    for (std::size_t g = 0; g < font.widths.size(); ++g)
        EXPECT_EQ(fine.widths[g], font.widths[g] * 2) << "glyph " << g;
    // So a text takes the units it took, and the lines of the screens are where they were.
    render::two_plane_renderer r(2);
    for (const char* text :
         {"New game", "Load game", "Orrow hammer and sparks", "Restore all defaults",
          "Every nine centuries the Ebb crosses it,", "wWmMiIlL.,;:'\"!?"})
        EXPECT_EQ(r.text_width(fine, text), r.text_width(font, text)) << text;
    EXPECT_EQ(fine.rows_in_units(), font.rows_in_units());
}

TEST(long_ebb_fine_text, the_finish_is_drawn_on_a_picture_of_two_pixels_to_a_unit_and_only_there) {
    long_ebb_run run(fresh_dir("starspeed_long_ebb_fine_text_drawn"));
    ASSERT_TRUE(run.start());
    const content::font font = run.game->font();
    ASSERT_TRUE(font.fine);
    content::font blocks = font;
    blocks.fine.reset();
    const std::string text = "Settings Load game";
    // At 2 pixels to a unit the font alone is drawn in blocks of 2 by 2 pixels: no block is split.
    const auto coarse = text_at(blocks, 2, text);
    EXPECT_EQ(split_blocks(coarse, 0, 0, coarse.width, coarse.height), 0);
    // With its finish the edges of the letters are smooth: many blocks are split, and the letters
    // stand where they stood (the same pixels are lit to within a letter's edge).
    const auto smooth = text_at(font, 2, text);
    EXPECT_GT(split_blocks(smooth, 0, 0, smooth.width, smooth.height), 300);
    ASSERT_EQ(smooth.pixels.size(), coarse.pixels.size());
    int differing_places = 0, lit_coarse = 0, lit_smooth = 0;
    for (std::size_t i = 0; i < smooth.pixels.size(); i += 4) {
        const bool a = coarse.pixels[i] > 130, b = smooth.pixels[i] > 130;
        lit_coarse += a;
        lit_smooth += b;
        differing_places += a != b;
    }
    EXPECT_GT(lit_smooth, 0);
    EXPECT_LT(differing_places, lit_coarse / 2) << "the letters have moved";
    EXPECT_NEAR(lit_smooth, lit_coarse, lit_coarse / 5) << "the letters have grown or shrunk";
    // At a pixel to a unit (the 1920 by 1080 screens) the font is drawn as it always was.
    const auto flat_with = text_at(font, 1, text), flat_without = text_at(blocks, 1, text);
    EXPECT_EQ(flat_with.pixels, flat_without.pixels);
}

TEST(long_ebb_fine_text, the_menu_is_drawn_in_the_finish_and_its_longest_label_fits) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_fine_text_menu"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    ASSERT_TRUE(through_the_title(walk));
    ASSERT_EQ(walk.screen_name(), "main_menu");
    // The chosen line, "New game" in the highlight's colour on its flat bar: its letters are
    // smooth, where drawn in blocks every 2 by 2 block of them would be one colour.
    const auto& picture = walk.picture();
    ASSERT_EQ(picture.width, 1920);
    EXPECT_GT(split_blocks(picture, 40, 340, 470, 396), 300)
        << "the menu's letters are drawn in blocks of 2 by 2 pixels";
    // Every line of every page, and the words of the title, fit the space in the finish as they
    // did in the font: the longest line of a page is within its width.
    const auto& font = run.game->font();
    ASSERT_TRUE(font.fine);
    render::two_plane_renderer r(2);
    const auto menus = json_of("menus.json");
    std::size_t longest = 0;
    for (const auto& [name, page] : menus.at("pages").items()) {
        const int x = page.at("lines").at("x").get<int>(), width = page.at("lines").at("width").get<int>();
        for (const auto& choice : page.at("choices")) {
            const auto label = choice.at("label").get<std::string>();
            const int units = r.text_width(*font.fine, label);
            EXPECT_EQ(units, r.text_width(font, label)) << label;
            EXPECT_LE(units, width) << name << ": '" << label << "' is wider than its line";
            EXPECT_LE(x + units, 960) << name << ": '" << label << "' leaves the screen";
            longest = std::max(longest, label.size());
        }
    }
    EXPECT_GE(longest, 20u);
    for (const auto& step : json_of("sequences/title.json").at("steps"))
        if (step.contains("text")) {
            const int units = r.text_width(*font.fine, step.at("text").get<std::string>());
            EXPECT_LE(units, 960) << step.at("text");
            EXPECT_LE(step.at("x").get<int>() + units / 2, 960) << step.at("text");
        }
}
