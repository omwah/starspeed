// The controls' ready-made colour schemes: every one names every colour, in words that can be read
// on what is behind them, over small-trade's palette in both its looks and over palettes nothing
// like it; and no two are alike.
#include "games/common/screens/control_skin_json.h"
#include "games/common/screens/controls_test.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"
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
        const int apart = ui::contrast(ui::rgb_in(palette, mark), ui::rgb_in(palette, ground));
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
    // (This look's slider thumbs are pictures with an edge of their own, which is what tells them.)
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

TEST(control_schemes, a_check_box_a_switch_and_a_pair_can_be_seen_in_each) {
    const auto palette = palette_of_the_pack();
    const auto apart = [&](int a, int b) {
        return ui::contrast(palette.colors[static_cast<std::size_t>(a)],
                            palette.colors[static_cast<std::size_t>(b)]);
    };
    content::font font;
    font.first_char = 32;
    font.glyph_count = 95;
    font.height = 16;
    font.fixed_width = 6;
    font.glyphs.assign(95, std::vector<std::uint8_t>(16, 0xF8));
    font.glyphs[0].assign(16, 0);
    const auto bindings = ui::default_bindings();
    for (const auto& scheme : ui::control_schemes()) {
        const auto theme = ui::scheme_theme(scheme.name, palette);
        auto skin = ui::themed_skin(theme);
        skin.row = 24;
        for (const auto style :
             {ui::toggle_style::check, ui::toggle_style::toggle_switch, ui::toggle_style::pair})
            for (const bool greyed : {false, true})
                for (const bool on : {false, true}) {
                    SCOPED_TRACE(std::string(scheme.name) + " " +
                                 std::to_string(static_cast<int>(style)) +
                                 (greyed ? " greyed" : "") + (on ? " on" : " off"));
                    ui::control_page page;
                    // (The one below takes the focus where this one is greyed.)
                    page.toggle("Lamps", on, {.enabled = !greyed, .style = style});
                    page.toggle("Other", on);
                    ui::control_set set;
                    render::indexed_renderer r;
                    r.clear(0, static_cast<std::uint8_t>(theme.at("background")));
                    ASSERT_TRUE(set.set(std::move(page), r, font, skin, {0, 0, 320, 200}));
                    set.draw(r, font, skin);
                    const auto mark = set.find("Lamps")->mark;
                    std::set<int> seen;
                    for (int y = mark.y; y < mark.y + mark.h; ++y)
                        for (int x = mark.x; x < mark.x + mark.w; ++x)
                            seen.insert(r.get_pixel(0, x, y));
                    // (The row's ground: the focus's, or the page's.)
                    const int ground = theme.at(greyed ? "background" : "row_focus");
                    const int ink = theme.at(greyed ? "text_greyed" : "row_focus_text");
                    ASSERT_TRUE(seen.contains(ink));
                    EXPECT_GE(apart(ink, ground), 300);
                    if (style == ui::toggle_style::toggle_switch && on && !greyed) {
                        ASSERT_TRUE(seen.contains(theme.at("switch_on")));
                        EXPECT_GE(apart(ink, theme.at("switch_on")), 300);
                    }
                    if (style == ui::toggle_style::pair) {
                        ASSERT_TRUE(seen.contains(theme.at("switch_off")));
                        EXPECT_GE(apart(ink, theme.at("switch_off")), greyed ? 300 : 450);
                    }
                }
    }
}

TEST(control_schemes,
     in_true_colour_each_is_in_its_own_colours_and_can_be_read_whatever_the_palette) {
    for (const auto& one : ui::control_schemes()) {
        const auto theme = ui::theme_as_it_is({std::string(one.name)});
        EXPECT_EQ(too_near(theme, {}), "") << one.name;
        for (const auto& [name, colour] : theme)
            EXPECT_TRUE(colour < 0 || ui::is_own_colour(colour)) << one.name << ": " << name;
        if (const auto* const parts = ui::colours_of_scheme(one.name)) {
            EXPECT_EQ(theme.at("panel"), ui::own_colour(parts->panel)) << one.name;
            EXPECT_EQ(theme.at("text"), ui::own_colour(parts->text)) << one.name;
        }
    }
    // (A colour that is hard to read keeps its hue: ember's greyed words are no blue.)
    const auto greyed =
        ui::rgb_of_own(ui::theme_as_it_is({.name = std::string("ember")}).at("text_greyed"));
    EXPECT_GT(greyed.r, greyed.g);
    EXPECT_GE(greyed.g, greyed.b);
    // (One of the game's single colours is itself, and one left out is not drawn.)
    ui::page_scheme own{"ember"};
    own.own["mark"] = content::rgb{255, 255, 1}, own.own["button_edge"] = std::nullopt;
    const auto theme = ui::theme_as_it_is(own);
    EXPECT_EQ(theme.at("mark"), ui::own_colour({255, 255, 1}));
    EXPECT_EQ(theme.at("button_edge"), -1);
}

TEST(control_schemes, a_colour_that_cannot_be_read_goes_only_as_far_as_it_must) {
    const content::palette none{};
    const auto ground = ui::own_colour({40, 40, 40});
    const auto legible = ui::own_colour({250, 240, 10});
    EXPECT_EQ(ui::legible_entry(none, legible, ground, ui::words_apart), legible);
    const auto found =
        ui::legible_entry(none, ui::own_colour({60, 20, 20}), ground, ui::words_apart);
    ASSERT_TRUE(ui::is_own_colour(found));
    EXPECT_GE(ui::contrast(ui::rgb_of_own(found), {40, 40, 40}), ui::words_apart);
    EXPECT_GT(ui::rgb_of_own(found).r, ui::rgb_of_own(found).g); // (still a red)
}
