// The page that shows the controls (`--ui-test`) as packs/examples/small-trade gives it: every
// control is reached with a pad alone, both skins draw it, and a recording of it comes out the same
// each time it is played.
#include "games/common/screens/controls_test.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"
#include "run_program.h"
#include "temp_root.h"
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

namespace fs = std::filesystem;
const fs::path pack = fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade";

std::optional<std::vector<std::uint8_t>> file_of(const std::string& path) {
    std::ifstream in(pack / path, std::ios::binary);
    if (!in)
        return std::nullopt;
    return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>()};
}

std::shared_ptr<const content::image> picture_of(std::string_view name) {
    const auto bytes = file_of("pictures/" + std::string(name) + ".png");
    if (!bytes)
        return nullptr;
    auto image = formats::decode_png(*bytes);
    if (!image)
        return nullptr;
    return std::make_shared<const content::image>(std::move(*image));
}

/// The page read with `layout` for its layout file.
core::result<screens::controls_test_setup> read_with(const std::string& layout) {
    return screens::read_controls_test(
        [&](const std::string& path) -> std::optional<std::vector<std::uint8_t>> {
            if (path == "layouts/controls_test.json")
                return std::vector<std::uint8_t>(layout.begin(), layout.end());
            return file_of(path);
        },
        picture_of);
}

screens::controls_test_setup setup_of_the_pack() {
    auto setup = screens::read_controls_test(file_of, picture_of);
    EXPECT_TRUE(setup) << setup.error().message;
    return setup ? std::move(*setup) : screens::controls_test_setup{};
}

content::font block_font() {
    content::font font;
    font.first_char = 32;
    font.glyph_count = 95;
    font.height = 10;
    font.fixed_width = 6;
    font.glyphs.assign(95, std::vector<std::uint8_t>(10, 0xF8));
    return font;
}

struct driven {
    screens::controls_test_screen screen{setup_of_the_pack()};
    input::bindings bindings = ui::default_bindings();
    input::input_state in{bindings};
    render::indexed_renderer r;
    content::font font = block_font();
    ui::theme colours;
    bool left = false;

    void tick() {
        ui::screen_context ctx{r, in, font, colours};
        if (screen.update(ctx).what == ui::screen_action::kind::pop)
            left = true;
        in.end_tick();
    }
    void press(const char* code) {
        in.handle({input::input_event::kind::button, code, true, 0, 0});
        tick();
        in.handle({input::input_event::kind::button, code, false, 0, 0});
        tick();
    }
};

} // namespace

TEST(controls_page, a_palette_and_an_icon_in_full_colour_are_taken) {
    auto layout = nlohmann::json::parse(*file_of("layouts/controls_test.json"));
    layout["palette"] = "full";
    layout["icon"] = {{"picture", "full"}, {"cut", {2, 1, 3, 2}}};
    const auto text = layout.dump();
    content::palette game;
    game.colors[40] = {1, 2, 3};
    const auto setup = screens::read_controls_test(
        [&](const std::string& path) -> std::optional<std::vector<std::uint8_t>> {
            if (path == "layouts/controls_test.json")
                return std::vector<std::uint8_t>(text.begin(), text.end());
            return file_of(path);
        },
        [](std::string_view name) -> std::shared_ptr<const content::image> {
            if (name != "full")
                return picture_of(name);
            auto full = std::make_shared<content::image>();
            full->width = 8, full->height = 4, full->format = content::pixel_format::rgba8;
            for (int i = 0; i < 32; ++i)
                full->pixels.insert(full->pixels.end(), {static_cast<std::uint8_t>(i), 5, 6, 255});
            return full;
        },
        nullptr, game);
    ASSERT_TRUE(setup) << setup.error().message;
    EXPECT_EQ(setup->palette->pal->colors[40], game.colors[40]);
    ASSERT_EQ(setup->icon->pixels.size(), 3u * 2 * 4);
    EXPECT_EQ(setup->icon->pixels[0], 10);     // (2, 1)
    EXPECT_EQ(setup->icon->pixels[3 * 4], 18); // (2, 2)
}

TEST(controls_page, every_control_of_every_tab_is_reached_with_a_pad) {
    for (int tab = 0; tab < 3; ++tab) {
        SCOPED_TRACE(tab);
        driven d;
        d.tick();
        // (To the tabs, and along them.)
        for (int i = 0; i < 8 && d.screen.controls().focus() != "Page"; ++i)
            d.press("pad:dpad_down");
        ASSERT_EQ(d.screen.controls().focus(), "Page");
        for (int i = 0; i < tab; ++i)
            d.press("pad:dpad_right");
        ASSERT_EQ(d.screen.values().tab, tab);
        // Every place reachable from the tabs by directions alone (a path is pressed from a page
        // made afresh, so that a value a direction changes does not matter).
        const std::vector<std::string> ways = {"pad:dpad_up", "pad:dpad_down", "pad:dpad_left",
                                               "pad:dpad_right"};
        std::set<std::string> seen{"Page"};
        std::vector<std::vector<std::string>> paths{{}};
        for (std::size_t k = 0; k < paths.size(); ++k)
            for (const auto& way : ways) {
                driven e;
                e.tick();
                for (int i = 0; i < 8 && e.screen.controls().focus() != "Page"; ++i)
                    e.press("pad:dpad_down");
                for (int i = 0; i < tab; ++i)
                    e.press("pad:dpad_right");
                for (const auto& step : paths[k])
                    e.press(step.c_str());
                e.press(way.c_str());
                if (e.screen.values().tab == tab &&
                    seen.insert(e.screen.controls().focus()).second) {
                    auto path = paths[k];
                    path.push_back(way);
                    paths.push_back(path);
                }
            }
        for (const auto& c : d.screen.controls().placed()) {
            if (c.focusable) {
                EXPECT_TRUE(seen.contains(c.id)) << c.id;
            }
        }
    }
}

TEST(controls_page, both_skins_draw_it_and_back_leaves) {
    driven d;
    d.tick();
    ui::screen_context ctx{d.r, d.in, d.font, d.colours};
    d.r.begin_frame(d.screen.layout());
    d.screen.draw(ctx);
    const auto plain = d.r.screen_image().pixels;
    for (int i = 0; i < 4 && d.screen.controls().focus() != "Skin"; ++i)
        d.press("pad:dpad_up");
    d.press("pad:dpad_right");
    EXPECT_EQ(d.screen.values().skin, 1);
    d.screen.draw(ctx);
    EXPECT_NE(d.r.screen_image().pixels, plain);
    EXPECT_FALSE(d.left);
    d.press("pad:east");
    EXPECT_TRUE(d.left);
}

#ifdef STARSPEED_LAUNCHER

TEST(controls_page, a_recording_of_it_played_twice_gives_the_same_pictures) {
    const fs::path work = starspeed::test_files::temp_root() / "controls_page";
    fs::create_directories(work);
    const auto recording = fs::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/controls_page.input";
    std::string hashes[2];
    for (int run = 0; run < 2; ++run) {
        const auto out = work / ("hashes" + std::to_string(run) + ".txt");
        fs::remove(out);
        const auto quoted = [](const fs::path& p) { return "\"" + p.string() + "\""; };
        const std::string command = quoted(STARSPEED_LAUNCHER) + " --data " + quoted(pack) +
                                    " --save-dir " + quoted(work / "saves") + " --settings " +
                                    quoted(work / "none.toml") + " --no-sound --ui-test --replay " +
                                    quoted(recording) + " --picture-hashes " + quoted(out);
        ASSERT_EQ(starspeed::test_files::run_program(command, work / "out.txt"), 0)
            << starspeed::test_files::printed_text(work / "out.txt");
        std::ifstream in(out);
        hashes[run] = {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }
    EXPECT_FALSE(hashes[0].empty());
    EXPECT_EQ(hashes[0], hashes[1]);
}

#endif

namespace {

std::string layout_of_the_pack() {
    const auto bytes = file_of("layouts/controls_test.json").value_or(std::vector<std::uint8_t>{});
    return {bytes.begin(), bytes.end()};
}

/// The pack's layout with `colours` for its theme.
screens::controls_test_setup themed(const std::string& colours) {
    auto layout = layout_of_the_pack();
    const std::string empty = "\"theme\": {},";
    const auto at = layout.find(empty);
    EXPECT_NE(at, std::string::npos);
    if (at != std::string::npos)
        layout.replace(at, empty.size(), "\"theme\": {" + colours + "},");
    auto setup = read_with(layout);
    EXPECT_TRUE(setup) << setup.error().message;
    return setup ? std::move(*setup) : screens::controls_test_setup{};
}

/// Every colour a skin draws in: its ground, its looks' and their pictures', and its backdrop's.
std::vector<int> colours_of(const screens::controls_test_skin& skin) {
    std::vector<int> out{skin.clear};
    const auto pixels = [&](const content::image& image) {
        for (const auto p : image.pixels)
            out.push_back(p);
    };
    for (const auto& [name, states] : skin.looks.looks)
        for (const auto& look : states) {
            for (const auto& colour : {look.text, look.fill, look.frame, look.mark})
                out.push_back(colour.value_or(-1));
            if (look.picture)
                for (const auto& part : look.picture->parts)
                    pixels(part);
        }
    if (skin.backdrop)
        pixels(*skin.backdrop);
    return out;
}

} // namespace

TEST(controls_page, the_theme_sets_every_colour_of_both_skins) {
    std::string all;
    for (const auto& [name, colour] : ui::default_theme())
        all += (all.empty() ? "\"" : ", \"") + name + "\": 7";
    const auto setup = themed(all);
    ASSERT_EQ(setup.skins.size(), 2u);
    for (const auto& skin : setup.skins)
        for (const int colour : colours_of(skin))
            ASSERT_TRUE(colour == 7 || colour == -1 || (colour == 0 && skin.backdrop))
                << skin.name << ": " << colour;
}

TEST(controls_page, every_colour_of_the_theme_changes_something) {
    const auto as_it_is = setup_of_the_pack();
    ASSERT_EQ(as_it_is.skins.size(), 2u);
    for (const auto& [name, colour] : ui::default_theme()) {
        const auto setup = themed("\"" + name + "\": 7");
        ASSERT_EQ(setup.skins.size(), 2u);
        const bool changed = colours_of(setup.skins[0]) != colours_of(as_it_is.skins[0]) ||
                             colours_of(setup.skins[1]) != colours_of(as_it_is.skins[1]);
        // (These are still read, so that a pack which gives them is not refused, and no longer
        // colour anything.)
        const bool no_longer_used =
            name == "switch_edge" || name == "switch_on_edge" || name.starts_with("switch_knob");
        EXPECT_EQ(changed, !no_longer_used) << name;
    }
}

TEST(controls_page, a_colour_the_theme_does_not_have_is_told) {
    auto layout = layout_of_the_pack();
    layout.replace(layout.find("\"theme\": {},"), 13, "\"theme\": {\"buton\": 7},");
    const auto setup = read_with(layout);
    ASSERT_FALSE(setup);
    EXPECT_NE(setup.error().message.find("'buton'"), std::string::npos) << setup.error().message;
}
