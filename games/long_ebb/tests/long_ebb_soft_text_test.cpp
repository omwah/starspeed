// The soft faces of The Long Ebb: every face's letters have a solid inside and shaded edges, the
// bits of a face are the letters as they were before the edges were shaded, and text drawn in a
// face blends its edges on a truecolour picture, unless the game says soft_text = false.
#include "content/content.h"
#include "formats/modern/png_read.h"
#include "games/common/pack/font_atlas.h"
#include "games/common/pack/pack_manifest.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "render/two_plane_renderer.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using nlohmann::json;

std::string text_of(const std::string& path) {
    std::ifstream in(long_ebb_tests::game_dir + "/" + path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

/// Every face of every font file: its name and the font read from its atlas and measures.
std::vector<std::pair<std::string, content::font>> faces() {
    std::vector<std::pair<std::string, content::font>> out;
    for (const char* file : {"body", "talk", "closing"})
        for (const auto& measures : json::parse(text_of(std::string("fonts/") + file + ".json"))) {
            const auto name = measures.at("atlas").get<std::string>();
            const auto bytes = text_of("fonts/" + name);
            const auto atlas = formats::decode_png(
                {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
            EXPECT_TRUE(atlas) << name;
            if (!atlas)
                continue;
            auto font = games::pack::read_font_atlas(*atlas, measures.dump());
            EXPECT_TRUE(font) << name;
            if (font)
                out.emplace_back(name, std::move(*font));
        }
    return out;
}

/// Text in `font` on a field of one colour (grey 30), in grey 230.
content::image text_on_field(const content::font& font, bool soft, const std::string& text) {
    render::two_plane_renderer r(font.detail);
    std::vector<content::rgb> colours(256);
    for (std::size_t i = 0; i < 256; ++i)
        colours[i] = {static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i),
                      static_cast<std::uint8_t>(i)};
    r.set_palette(0, colours);
    r.set_soft_text(soft);
    r.begin_frame({160, 40});
    r.clear(0, 30);
    render::text_style style;
    style.fg = 230;
    r.draw_text(render::view{}, font, style, 4, 4, text);
    return r.screen_image();
}

} // namespace

TEST(long_ebb_soft_text, each_face_has_a_solid_inside_and_shaded_edges) {
    const auto all = faces();
    ASSERT_EQ(all.size(), 9u); // (the body font's finer finish is the ninth)
    for (const auto& [name, font] : all) {
        ASSERT_TRUE(font.soft()) << name;
        int solid = 0, shaded = 0;
        std::set<int> shades;
        for (const auto& glyph : font.coverage)
            for (const int v : glyph) {
                solid += v == content::font::full_coverage;
                shaded += v > 0 && v < content::font::full_coverage;
                if (v > 0 && v < content::font::full_coverage)
                    shades.insert(v);
            }
        EXPECT_GT(solid, 500) << name;
        EXPECT_GT(shaded, 500) << name;
        EXPECT_GE(shades.size(), 8u) << name << " has too few shades for a smooth edge";
        // The bits are the letter as it was before: the pixels half ink or more.
        for (std::size_t g = 0; g < font.coverage.size(); ++g)
            for (int y = 0; y < font.rows(); ++y)
                for (int x = 0; x < font.coverage_stride; ++x) {
                    const int v =
                        font.coverage[g][static_cast<std::size_t>(y * font.coverage_stride + x)];
                    const bool bit =
                        font.glyphs[g][static_cast<std::size_t>(y * font.row_bytes + x / 8)] &
                        (0x80 >> (x % 8));
                    ASSERT_EQ(bit, v * 2 >= content::font::full_coverage) << name;
                }
    }
}

TEST(long_ebb_soft_text, text_has_blended_edges_and_with_the_switch_off_has_none) {
    for (const auto& [name, font] : faces()) {
        const auto soft = text_on_field(font, true, "Seven suns sit in a fold of dust");
        const auto hard = text_on_field(font, false, "Seven suns sit in a fold of dust");
        ASSERT_EQ(soft.pixels.size(), hard.pixels.size());
        int between = 0, between_hard = 0, solid = 0;
        for (std::size_t i = 0; i < soft.pixels.size(); i += 4) {
            const int v = soft.pixels[i], h = hard.pixels[i];
            between += v > 30 && v < 230;
            between_hard += h > 30 && h < 230;
            solid += v == 230;
        }
        EXPECT_GT(between, 200) << name;
        EXPECT_GT(solid, 200) << name;
        EXPECT_EQ(between_hard, 0) << name << " (switched off)";
    }
}

TEST(long_ebb_soft_text, the_game_blends_its_edges_and_filters_its_window) {
    const std::array<std::string_view, 1> modules{"starspeed.long_ebb"};
    const auto manifest = games::pack::read_pack_manifest(text_of("game.toml"), modules);
    ASSERT_TRUE(manifest) << manifest.error().message;
    ASSERT_TRUE(manifest->display);
    EXPECT_TRUE(manifest->display->soft_text);
    EXPECT_NE(text_of("game.toml").find("soft_text"), std::string::npos);
    EXPECT_TRUE(manifest->display->smooth);
}
