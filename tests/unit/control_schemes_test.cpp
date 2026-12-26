// The controls' ready-made colour schemes: every one names every colour, in words that can be read
// on what is behind them, over small-trade's palette in both its looks and over palettes nothing
// like it; and no two are alike.
#include "games/common/screens/control_skin_json.h"
#include "games/common/screens/controls_test.h"
#include "games/common/ui/control_schemes.h"
#include "wide/formats/png_read.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

const std::filesystem::path pack =
    std::filesystem::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade";

std::vector<std::uint8_t> bytes_of(const std::string& path) {
    std::ifstream in(pack / path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

content::palette palette_of_the_pack() {
    const auto image = formats::decode_png(bytes_of("pictures/frame.png"));
    EXPECT_TRUE(image && image->pal);
    return image && image->pal ? *image->pal : content::palette{};
}

/// The pairs of `theme` that are nearer in lightness than they are to be.
std::string too_near(const ui::control_theme& theme, const content::palette& palette) {
    std::string out;
    for (const auto& pair : ui::legible_colours()) {
        const int mark = theme.find(pair.mark)->second, ground = theme.find(pair.ground)->second;
        const int apart = ui::contrast(palette.colors[static_cast<std::size_t>(mark)],
                                       palette.colors[static_cast<std::size_t>(ground)]);
        if (apart < pair.least)
            out += std::string(pair.mark) + " on " + std::string(pair.ground) + ": " +
                   std::to_string(apart) + " of " + std::to_string(pair.least) + "\n";
    }
    return out;
}

} // namespace

TEST(control_schemes, there_are_twelve_and_the_first_is_the_default) {
    const auto schemes = ui::control_schemes();
    ASSERT_EQ(schemes.size(), 12u);
    EXPECT_EQ(schemes.front().name, ui::default_scheme);
    std::set<std::string_view> names, labels;
    for (const auto& s : schemes)
        names.insert(s.name), labels.insert(s.label);
    EXPECT_EQ(names.size(), 12u);
    EXPECT_EQ(labels.size(), 12u);
    EXPECT_EQ(ui::scheme_index("contrast"), 11);
    EXPECT_EQ(ui::scheme_index("mauve"), -1);
    const auto said = ui::no_such_scheme("mauve");
    for (const auto name : names)
        EXPECT_NE(said.find(name), std::string::npos) << said;
}

TEST(control_schemes, contrast_is_the_accessibility_guidelines) {
    EXPECT_NEAR(ui::contrast({0, 0, 0}, {255, 255, 255}), 2100, 2);
    EXPECT_EQ(ui::contrast({9, 80, 7}, {9, 80, 7}), 100);
    EXPECT_NEAR(ui::contrast({255, 255, 255}, {118, 118, 118}), 454, 2); // (a pair often quoted)
}

TEST(control_schemes, each_names_every_colour_and_can_be_read) {
    const auto palette = palette_of_the_pack();
    for (const auto& s : ui::control_schemes()) {
        SCOPED_TRACE(s.name);
        const auto theme = ui::scheme_theme(s.name, palette);
        ASSERT_EQ(theme.size(), ui::default_theme().size());
        for (const auto& [name, entry] : ui::default_theme()) {
            ASSERT_TRUE(theme.contains(name)) << name;
            EXPECT_TRUE(theme.at(name) == -1 || (theme.at(name) > 0 && theme.at(name) < 256));
        }
        EXPECT_EQ(too_near(theme, palette), "");
        // (A scroll bar is told from the track it runs on.)
        EXPECT_GE(ui::contrast(palette.colors[static_cast<std::size_t>(theme.at("scroll_bar"))],
                               palette.colors[static_cast<std::size_t>(theme.at("scroll_track"))]),
                  150);
    }
}

TEST(control_schemes, the_default_as_the_two_looks_draw_it_can_be_read) {
    const auto palette = palette_of_the_pack();
    EXPECT_EQ(too_near(ui::default_theme(), palette), "") << "plain";
    // (Over the pack's palette it is found as it is written: every entry is the one it names.)
    for (const auto& [name, entry] : ui::scheme_theme(ui::default_scheme, palette))
        EXPECT_EQ(entry, ui::default_theme().at(name)) << name;
    auto theme = ui::default_theme();
    const auto file = bytes_of("layouts/control_skins/pictures.json");
    const auto skin = nlohmann::json::parse(file.begin(), file.end());
    for (const auto& [name, entry] : skin.at("theme").items())
        theme[name] = entry.get<int>();
    // (This look's knobs are pictures with an edge of their own, which is what tells them.)
    theme["switch_knob"] = theme["switch_knob_edge"];
    theme["slider_thumb"] = theme["slider_thumb_edge"];
    EXPECT_EQ(too_near(theme, palette), "") << "pictures";
}

TEST(control_schemes, no_two_are_alike) {
    const auto palette = palette_of_the_pack();
    const auto seen = [&](std::string_view scheme, const char* name) {
        return palette.colors[static_cast<std::size_t>(ui::scheme_theme(scheme, palette).at(name))];
    };
    const auto schemes = ui::control_schemes();
    for (std::size_t a = 0; a < schemes.size(); ++a)
        for (std::size_t b = a + 1; b < schemes.size(); ++b) {
            int apart = 0;
            for (const char* const name :
                 {"background", "panel", "button", "button_edge", "text", "focus", "focus_edge"}) {
                const auto x = seen(schemes[a].name, name), y = seen(schemes[b].name, name);
                apart += std::abs(x.r - y.r) + std::abs(x.g - y.g) + std::abs(x.b - y.b);
            }
            EXPECT_GT(apart, 300) << schemes[a].name << " and " << schemes[b].name;
        }
}

TEST(control_schemes, can_be_read_over_other_palettes) {
    // (A cube of 6 to a side, a ramp of greys, and one with nothing but red and its shades beside
    // white: as far as each has the colours, words stand clear of their ground.)
    content::palette cube, greys, reds;
    for (int i = 0; i < 256; ++i) {
        const auto n = [](int v) { return static_cast<std::uint8_t>(v); };
        const auto at = static_cast<std::size_t>(i);
        cube.colors[at] = {n(i / 36 % 6 * 51), n(i / 6 % 6 * 51), n(i % 6 * 51)};
        greys.colors[at] = {n(i), n(i), n(i)};
        reds.colors[at] = i < 128 ? content::rgb{n(i * 2), 0, 0}
                                  : content::rgb{255, n(i * 2 - 256), n(i * 2 - 256)};
    }
    for (const auto* palette : {&cube, &greys, &reds})
        for (const auto& s : ui::control_schemes())
            EXPECT_EQ(too_near(ui::scheme_theme(s.name, *palette), *palette), "") << s.name;
}

TEST(control_schemes, a_look_takes_one_from_its_file_and_the_theme_goes_over_it) {
    const auto pictures = [](std::string_view name) -> std::shared_ptr<const content::image> {
        auto image = formats::decode_png(bytes_of("pictures/" + std::string(name) + ".png"));
        return image ? std::make_shared<const content::image>(std::move(*image)) : nullptr;
    };
    const auto read = [&](const std::string& change) {
        auto bytes = bytes_of("layouts/controls_test.json");
        std::string text(bytes.begin(), bytes.end());
        const std::string empty = "\"theme\": {},";
        text.replace(text.find(empty), empty.size(), change);
        return screens::read_controls_test(
            [&](const std::string& path) -> std::optional<std::vector<std::uint8_t>> {
                if (path == "layouts/controls_test.json")
                    return std::vector<std::uint8_t>(text.begin(), text.end());
                return bytes_of(path);
            },
            pictures);
    };
    const auto palette = palette_of_the_pack();
    const auto fill = [](const screens::controls_look& look) {
        return look.looks.look("button", "", ui::control_state::normal).fill.value_or(-1);
    };
    const auto text = [](const screens::controls_look& look) {
        return look.looks.look("words", "", ui::control_state::normal).text.value_or(-1);
    };
    const auto ember = read(R"("scheme": "ember",)");
    ASSERT_TRUE(ember) << ember.error().message;
    const auto want = ui::scheme_theme("ember", palette);
    EXPECT_EQ(ember->scheme, 1);
    EXPECT_EQ(fill(ember->skins[0]), want.at("button"));
    for (const auto& skin : ember->skins)
        EXPECT_EQ(text(skin), want.at("text")) << skin.name;
    ASSERT_EQ(ember->schemes.size(), 12u);
    EXPECT_EQ(fill(ember->schemes[9][0]), ui::scheme_theme("paper", palette).at("button"));
    const auto over = read(R"("scheme": "ember", "theme": {"button": 7},)");
    ASSERT_TRUE(over) << over.error().message;
    EXPECT_EQ(fill(over->skins[0]), 7);
    // (Words have a colour always, and a name of a look or a colour that is none is refused.)
    const auto bare = read(R"("theme": {"text": -1},)");
    ASSERT_FALSE(bare);
    EXPECT_NE(bare.error().message.find("'text'"), std::string::npos) << bare.error().message;
    EXPECT_FALSE(read(R"("theme": {"buton": 7},)"));
    EXPECT_TRUE(read(R"("theme": {"button": -1},)"));
    const auto wrong = read(R"("scheme": "mauve",)");
    ASSERT_FALSE(wrong);
    EXPECT_NE(wrong.error().message.find("no colour scheme called 'mauve'"), std::string::npos)
        << wrong.error().message;
}
