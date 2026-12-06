// Screens that measure a font themselves measure a font finer than a unit in units: a font drawn
// three times as fine lays out as the same font a pixel to a unit.
#include "games/common/campaign/ending_screen.h"
#include "games/common/supply/original_ending_layout.h"
#include "games/common/ui/quit_prompt.h"
#include "render/two_plane_renderer.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

/// Letters A to Z, proportional: a letter's width is 3 to 6, its ink a block with gaps, five rows
/// and a descender of two, one blank column after each.
content::font coarse_font() {
    content::font f;
    f.first_char = ' ';
    f.glyph_count = 96;
    f.height = 5;
    f.descender = 2;
    f.spacing = 1;
    for (int g = 0; g < f.glyph_count; ++g) {
        const int width = g == 0 ? 3 : 3 + g % 4;
        f.widths.push_back(static_cast<std::uint8_t>(width));
        std::vector<std::uint8_t> rows(7, 0);
        if (g != 0)
            for (int r = 1; r < 6; ++r)
                rows[static_cast<std::size_t>(r)] =
                    static_cast<std::uint8_t>((0xFF << (8 - width)) & (r % 2 ? 0xFF : 0xA8));
        f.glyphs.push_back(rows);
    }
    return f;
}

/// `f` with each of its pixels made `n` x `n`, and its measures in those: the same letters, `n`
/// times as fine.
content::font finer(const content::font& f, int n) {
    content::font out = f;
    out.detail = n;
    out.height = f.height * n;
    out.descender = f.descender * n;
    out.spacing = f.spacing * n;
    out.fixed_width = f.fixed_width * n;
    for (auto& w : out.widths)
        w = static_cast<std::uint8_t>(w * n);
    out.row_bytes = (f.row_bytes * 8 * n + 7) / 8;
    out.glyphs.clear();
    for (const auto& glyph : f.glyphs) {
        std::vector<std::uint8_t> big(static_cast<std::size_t>(f.rows() * n * out.row_bytes), 0);
        for (int r = 0; r < f.rows() * n; ++r)
            for (int c = 0; c < f.row_bytes * 8 * n; ++c) {
                const int sr = r / n, sc = c / n;
                if (glyph[static_cast<std::size_t>(sr * f.row_bytes + sc / 8)] & (0x80 >> (sc % 8)))
                    big[static_cast<std::size_t>(r * out.row_bytes + c / 8)] |=
                        static_cast<std::uint8_t>(0x80 >> (c % 8));
            }
        out.glyphs.push_back(big);
    }
    return out;
}

/// The quit prompt drawn in `font` on a picture three pixels to a unit.
content::image prompt_in(const content::font& font) {
    render::two_plane_renderer r(3);
    std::vector<content::rgb> colours(256);
    for (std::size_t i = 0; i < 256; ++i)
        colours[i] = {static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i), 0};
    r.set_palette(0, colours);
    const ui::theme t;
    const auto b = ui::default_bindings();
    input::input_state in(b);
    ui::screen_context ctx{r, in, font, t};
    ui::confirm_prompt prompt("QUIT THE GAME?  Y/N", "OR NOT",
                              [] { return ui::screen_action::quit(); });
    prompt.draw(ctx);
    return r.screen_image();
}

/// How the ending's page breaks its words in `font`.
std::vector<std::string> ending_lines(const content::font& font) {
    common::ending_screen::assets a;
    a.font = font;
    a.layout = supply::original_ending_layout({});
    a.palette_picture.pal = content::palette{};
    a.scene = std::make_shared<formats::pan_file>();
    a.page.paragraphs = {
        "THE LONG WAY HOME WAS LONGER THAN ANY OF US HAD THOUGHT, AND WE CAME BACK "
        "TO FIND THE WORLD WE LEFT HAD GONE ON WITHOUT US FOR MANY YEARS.",
        "SHORT ONE."};
    a.page.prompt = "PRESS A KEY";
    common::ending_screen screen(std::move(a), core::shared_rng(5));
    return screen.lines();
}

} // namespace

TEST(fine_font, measures_in_units) {
    const auto coarse = coarse_font(), fine = finer(coarse, 3);
    EXPECT_EQ(fine.rows_in_units(), coarse.rows());
    EXPECT_EQ(coarse.rows_in_units(), coarse.rows());
    EXPECT_EQ(fine.units(10), 4);
    EXPECT_EQ(coarse.units(10), 10);
}

TEST(fine_font, the_quit_prompt_lays_out_as_with_the_coarse_font) {
    const auto coarse = coarse_font();
    EXPECT_EQ(prompt_in(finer(coarse, 3)).pixels, prompt_in(coarse).pixels);
}

TEST(fine_font, the_endings_page_breaks_as_with_the_coarse_font) {
    const auto coarse = coarse_font();
    const auto lines = ending_lines(coarse);
    EXPECT_GT(lines.size(), 3u); // (the long paragraph takes more than a line)
    EXPECT_EQ(ending_lines(finer(coarse, 3)), lines);
}

namespace {

/// A font two pixels to a unit with one glyph ('A', 4 wide): a solid column then two shades, a
/// row of them, then clear.
content::font soft_font() {
    content::font f;
    f.first_char = 'A';
    f.glyph_count = 1;
    f.height = 3;
    f.detail = 2;
    f.fixed_width = 4;
    f.row_bytes = 1;
    f.coverage_stride = 8;
    f.coverage.push_back({16, 4,  8, 0, 0, 0, 0, 0, //
                          16, 4,  8, 0, 0, 0, 0, 0, //
                          16, 12, 8, 0, 0, 0, 0, 0});
    f.glyphs.push_back({0xA0, 0xA0, 0xA0});
    return f;
}

/// 'A' drawn in `font` in colour 200 (white, (200,200,200)) on a field of pixels coloured by hand.
content::image soft_picture(const content::font& font, bool soft) {
    render::two_plane_renderer r(2);
    std::vector<content::rgb> colours(256);
    for (std::size_t i = 0; i < 256; ++i)
        colours[i] = {static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i),
                      static_cast<std::uint8_t>(i)};
    r.set_palette(0, colours);
    r.set_soft_text(soft);
    r.begin_frame({16, 8});
    r.clear(0, 20);
    render::text_style style;
    style.fg = 200;
    r.draw_text(render::view{}, font, style, 1, 1, "A");
    return r.screen_image();
}

} // namespace

TEST(soft_text, the_edge_pixels_are_between_the_ink_and_what_lies_under_and_the_inside_is_solid) {
    const auto image = soft_picture(soft_font(), true);
    const auto at = [&](int x, int y) {
        return image.pixels[(static_cast<std::size_t>(y) * 32 + x) * 4];
    };
    // The glyph's pixel (0, 0) is at picture pixel (2, 2).
    EXPECT_EQ(at(2, 2), 200);
    EXPECT_EQ(at(3, 2), 20 + (200 - 20) * 4 / 16);
    EXPECT_EQ(at(4, 2), 20 + (200 - 20) * 8 / 16);
    EXPECT_EQ(at(5, 2), 20);
    EXPECT_EQ(at(3, 4), 20 + (200 - 20) * 12 / 16);
}

TEST(soft_text, with_the_switch_off_the_picture_is_the_old_one) {
    auto hard = soft_font();
    hard.coverage.clear();
    EXPECT_EQ(soft_picture(soft_font(), false).pixels, soft_picture(hard, true).pixels);
    EXPECT_NE(soft_picture(soft_font(), true).pixels, soft_picture(soft_font(), false).pixels);
}

TEST(soft_text, is_the_same_each_time) {
    EXPECT_EQ(soft_picture(soft_font(), true).pixels, soft_picture(soft_font(), true).pixels);
}
