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
