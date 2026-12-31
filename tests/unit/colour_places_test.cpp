// Colours a pack gives as red, green and blue or by name: how they are read, the entries of a
// screen's palette they are put in, and that a menu, a sequence, a room and a form are
// drawn in them with their pictures as they were.
#include "full_colour_room.h"
#include "games/common/screens/form_json.h"
#include "games/common/screens/form_view.h"
#include "games/common/screens/window_backdrop.h"
#include "games/common/sequence/front_json.h"
#include "games/common/sequence/menu_screen.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence.h"
#include "games/common/sequence/sequence_screen.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/ui.h"
#include "games/wide/pack/window_layout_json.h"
#include "games/wide/supply/boxes_layout_json.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <bitset>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;

constexpr content::rgb gold{240, 201, 61}, rust{151, 71, 41};
const ui::colour_names names{{"gold", gold}, {"rust", rust}};

content::font letters() {
    content::font font;
    font.first_char = 32;
    font.glyph_count = 95;
    font.height = 8;
    font.fixed_width = 6;
    font.glyphs.assign(95, std::vector<std::uint8_t>(8, 0xFC));
    return font;
}

/// A picture `w` by `h` that uses the entries 1 to `used` in turn, each a shade of its own.
std::shared_ptr<content::image> shades(int w, int h, int used) {
    auto out = std::make_shared<content::image>();
    out->width = w, out->height = h;
    for (int i = 0; i < w * h; ++i)
        out->pixels.push_back(static_cast<std::uint8_t>(1 + i % used));
    out->pal.emplace();
    for (int i = 0; i < 256; ++i)
        out->pal->colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i), 3, 5};
    return out;
}

content::rgb seen(const content::image& p, int x, int y) {
    const auto at = static_cast<std::size_t>(y * p.width + x);
    if (p.format == content::pixel_format::indexed8)
        return p.pal->colors[p.pixels[at]];
    return {p.pixels[at * 4], p.pixels[at * 4 + 1], p.pixels[at * 4 + 2]};
}

/// How many pixels of `p` are of the colour `c`.
std::ptrdiff_t count_of(const content::image& p, const content::rgb& c) {
    std::ptrdiff_t n = 0;
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x)
            n += seen(p, x, y) == c;
    return n;
}

} // namespace

TEST(colour_places, a_colour_takes_the_entry_it_has_or_a_free_one_or_the_nearest) {
    content::palette pal{};
    for (std::size_t i = 0; i < 256; ++i)
        pal.colors[i] = {static_cast<std::uint8_t>(i), 0, 0};
    pal.colors[30] = gold;
    ui::colour_places places(pal);
    std::bitset<256> used;
    used.set();
    used.reset(100), used.reset(50);
    places.keep(used);
    EXPECT_EQ(places.entry(7), 7) << "a number is its own";
    EXPECT_EQ(places.entry(ui::own_colour(gold)), 30);
    EXPECT_EQ(places.entry(ui::own_colour(rust)), 100);
    EXPECT_EQ(places.entry(ui::own_colour({1, 2, 3})), 50);
    EXPECT_TRUE(places.left_out().empty());
    EXPECT_EQ(places.entry(ui::own_colour({200, 1, 0})), 200);
    ASSERT_EQ(places.left_out().size(), 1u);
    EXPECT_EQ(places.palette().colors[200], (content::rgb{200, 0, 0})) << "it stays as it was";
}

TEST(colour_places, an_entry_another_colour_is_named_by_is_not_given_away) {
    content::palette pal{};
    ui::colour_places places(pal);
    int first = ui::own_colour(gold), second = 239;
    std::vector<int*> both{&first, &second};
    places.place(both);
    EXPECT_EQ(second, 239);
    EXPECT_EQ(first, 238);
}

TEST(colour_places, a_colour_whose_entry_changes_on_the_screen_is_not_drawn_in_it) {
    content::palette pal{};
    pal.colors[12] = gold;
    ui::colour_places places(pal);
    places.leave(12);
    EXPECT_NE(places.entry(ui::own_colour(gold)), 12);
}

TEST(colour_reader, takes_an_entry_three_numbers_or_a_name_of_the_packs) {
    std::string why;
    const auto read = [&](const char* text, int low = 0) {
        return sequence::colour_of(nlohmann::json::parse(text), "colour", low, &names, why);
    };
    EXPECT_EQ(read("250"), 250);
    EXPECT_EQ(read("[151, 71, 41]"), ui::own_colour(rust));
    EXPECT_EQ(read("\"gold\""), ui::own_colour(gold));
    EXPECT_EQ(read("-1", -1), -1);
    for (const char* bad :
         {"256", "-1", "[1, 2]", "[1, 2, 256]", "[1.5, 2, 3]", "true", "\"tin\""}) {
        why.clear();
        EXPECT_FALSE(read(bad)) << bad;
        EXPECT_FALSE(why.empty()) << bad;
    }
}

TEST(colour_reader, a_name_the_pack_has_not_is_refused_in_a_menu_a_sequence_and_a_box) {
    const auto menus = sequence::read_menus(
        R"({"pages": {"main_menu": {"clear": "tin", "choices": [{"label": "Quit", "action": "quit"}]}}})",
        "menus.json", &names);
    ASSERT_FALSE(menus);
    EXPECT_NE(menus.error().message.find("tin"), std::string::npos) << menus.error().message;
    EXPECT_FALSE(sequence::read_sequence(R"({"steps": [{"text": "A", "colour": "tin"}]})",
                                         "sequences/a.json", &names));
    EXPECT_FALSE(
        supply::read_boxes_layout(R"({"words": {"colour": "tin"}})", "layouts/boxes.json", &names));
    const auto box = supply::read_boxes_layout(
        R"({"words": {"colour": "gold", "panel": -1, "frame": [1, 2, 3]}})", "layouts/boxes.json",
        &names);
    ASSERT_TRUE(box) << box.error().message;
    EXPECT_EQ(box->find("words")->colour, ui::own_colour(gold));
    EXPECT_EQ(box->find("words")->panel, -1);
}

TEST(own_colours, a_sequence_draws_its_words_in_them_and_its_picture_as_it_is) {
    const auto picture = shades(100, 50, 239 - 1); // (one entry is left)
    const auto read = sequence::read_sequence(
        R"({"space": [160, 100], "steps": [{"clear": 0}, {"picture": "p"},
            {"text": "AB", "x": 2, "y": 70, "colour": "gold"}, {"input": 0}]})",
        "sequences/a.json", &names);
    ASSERT_TRUE(read) << read.error().message;
    sequence::sequence_screen screen("s", *read, [&](std::string_view) { return picture; });
    const input::bindings bindings;
    const input::input_state input(bindings);
    const auto font = letters();
    const ui::theme colours;
    render::indexed_renderer r(read->space);
    ui::screen_context ctx{r, input, font, colours};
    static_cast<void>(screen.update(ctx));
    screen.draw(ctx);
    const auto& frame = r.screen_image();
    EXPECT_GT(count_of(frame, gold), 0);
    for (int y = 0; y < 50; ++y)
        for (int x = 0; x < 100; ++x)
            ASSERT_EQ(seen(frame, x, y), seen(*picture, x, y)) << x << ", " << y;
}

TEST(own_colours, a_menu_over_a_picture_in_full_colour_draws_its_words_in_the_games_colours) {
    auto picture = std::make_shared<content::image>();
    picture->width = 320, picture->height = 200;
    picture->format = content::pixel_format::rgba8;
    const content::rgb painted{11, 77, 143};
    for (int i = 0; i < 320 * 200; ++i)
        picture->pixels.insert(picture->pixels.end(), {painted.r, painted.g, painted.b, 255});
    content::palette game;
    game.colors[7] = rust, game.colors[8] = painted;
    // (Named as the background, or by the older key alone.)
    for (const char* const key : {"background", "full_colour"}) {
        const auto read = sequence::read_menus(
            std::string(R"({"pages": {"main_menu": {"space": [160, 100], ")") + key +
                R"(": "p", "lines": {"x": 10, "y": 60, "width": 100, "step": 10},
                 "colours": {"text": "gold", "highlight": 7},
                 "choices": [{"label": "One", "action": "quit"},
                             {"label": "Two", "action": "quit"}]}}})",
            "menus.json", &names);
        ASSERT_TRUE(read) << read.error().message;
        const auto lines = [] {
            std::vector<sequence::live_line> out;
            for (const char* const words : {"One", "Two"})
                out.push_back({{words, true}, [] { return ui::screen_action::none(); }});
            return out;
        };
        const input::bindings bindings;
        const input::input_state input(bindings);
        const auto font = letters();
        const ui::theme colours;
        render::two_plane_renderer full(2, {160, 100});
        render::indexed_renderer few({160, 100});
        for (render::renderer* const r :
             {static_cast<render::renderer*>(&full), static_cast<render::renderer*>(&few)}) {
            sequence::menu_screen screen(
                read->pages.at("main_menu"), lines, [&](std::string_view) { return picture; }, {},
                game);
            ui::screen_context ctx{*r, input, font, colours};
            static_cast<void>(screen.update(ctx));
            screen.draw(ctx);
            const auto& frame = r->screen_image();
            EXPECT_GT(count_of(frame, gold), 0) << key;
            EXPECT_GT(count_of(frame, rust), 0) << key;
            EXPECT_EQ(seen(frame, frame.width - 1, 0), painted) << key;
            EXPECT_EQ(seen(frame, 0, frame.height - 1), painted) << key;
        }
    }
}

TEST(own_colours, a_menu_draws_its_words_in_them_and_its_background_as_it_is) {
    const auto picture = shades(160, 100, 230);
    const auto read = sequence::read_menus(
        R"({"pages": {"main_menu": {"space": [160, 100], "background": "p",
             "lines": {"x": 10, "y": 60, "width": 100, "step": 10},
             "colours": {"text": "gold", "highlight": [151, 71, 41]},
             "choices": [{"label": "One", "action": "quit"}, {"label": "Two", "action": "quit"}]}}})",
        "menus.json", &names);
    ASSERT_TRUE(read) << read.error().message;
    const auto lines = [] {
        std::vector<sequence::live_line> out;
        for (const char* const words : {"One", "Two"})
            out.push_back({{words, true}, [] { return ui::screen_action::none(); }});
        return out;
    };
    sequence::menu_screen screen(read->pages.at("main_menu"), lines,
                                 [&](std::string_view) { return picture; });
    const input::bindings bindings;
    const input::input_state input(bindings);
    const auto font = letters();
    const ui::theme colours;
    render::indexed_renderer r({160, 100});
    ui::screen_context ctx{r, input, font, colours};
    static_cast<void>(screen.update(ctx));
    screen.draw(ctx);
    const auto& frame = r.screen_image();
    EXPECT_GT(count_of(frame, gold), 0);
    EXPECT_GT(count_of(frame, rust), 0);
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 160; ++x)
            ASSERT_EQ(seen(frame, x, y), seen(*picture, x, y)) << x << ", " << y;
}

/// (On a display of 256 colours they are the nearest there are.)
TEST(own_colours, a_game_in_true_colour_draws_them_over_a_picture_that_leaves_no_entry) {
    const auto picture = shades(160, 100, 239);
    const auto read = sequence::read_menus(
        R"({"pages": {"main_menu": {"space": [160, 100], "background": "p",
             "lines": {"x": 10, "y": 60, "width": 100, "step": 10},
             "colours": {"text": "gold", "highlight": "rust"},
             "choices": [{"label": "One", "action": "quit"}, {"label": "Two", "action": "quit"}]}}})",
        "menus.json", &names);
    ASSERT_TRUE(read) << read.error().message;
    const auto lines = [] {
        std::vector<sequence::live_line> out;
        for (const char* const words : {"One", "Two"})
            out.push_back({{words, true}, [] { return ui::screen_action::none(); }});
        return out;
    };
    const input::bindings bindings;
    const input::input_state input(bindings);
    const auto font = letters();
    const ui::theme colours;
    render::two_plane_renderer full(1, {160, 100}), kept_to_palette(1, {160, 100});
    kept_to_palette.set_draws_own_colours(false);
    render::indexed_renderer few({160, 100});
    std::vector<int> golden;
    for (render::renderer* const r :
         {static_cast<render::renderer*>(&full), static_cast<render::renderer*>(&kept_to_palette),
          static_cast<render::renderer*>(&few)}) {
        sequence::menu_screen screen(read->pages.at("main_menu"), lines,
                                     [&](std::string_view) { return picture; });
        ui::screen_context ctx{*r, input, font, colours};
        static_cast<void>(screen.update(ctx));
        screen.draw(ctx);
        const auto& frame = r->screen_image();
        golden.push_back(count_of(frame, gold) * count_of(frame, rust));
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 160; ++x)
                ASSERT_EQ(seen(frame, x, y), seen(*picture, x, y)) << x << ", " << y;
    }
    EXPECT_GT(golden[0], 0);
    EXPECT_EQ(golden[1], 0);
    EXPECT_EQ(golden[2], 0);
}

TEST(own_colours, the_windows_pages_have_them_beside_the_backdrop_and_the_planets_ramp) {
    const auto read = pack::read_window_pages_layout(
        R"({"backdrop": "p", "space": [160, 100], "window": [0, 0, 160, 100], "clear": [1, 2, 3],
            "menu": {"green": "gold", "white": 9}, "status_page": {"fore": [151, 71, 41]},
            "menu_controls": {"theme": {"button": "rust", "panel": -1}}})",
        "layouts/window_pages.json", &names);
    ASSERT_TRUE(read) << read.error().message;
    const auto picture = shades(160, 100, 230);
    auto layout = *read;
    auto palette = *picture->pal;
    const auto placed =
        screens::place_window_colours(layout, palette, nullptr, {}, picture, {}, true);
    const auto colour = [&](int entry) { return palette.colors[static_cast<std::size_t>(entry)]; };
    EXPECT_EQ(colour(layout.menu.green), gold);
    EXPECT_EQ(colour(layout.status.fore), rust);
    EXPECT_EQ(layout.menu_controls.theme.at("button"), layout.status.fore);
    EXPECT_EQ(layout.menu_controls.theme.at("panel"), -1);
    EXPECT_EQ(layout.menu.white, 9);
    EXPECT_TRUE(placed.entries.test(static_cast<std::size_t>(layout.menu.green)));
    for (int i = 1; i <= 230; ++i)
        EXPECT_EQ(colour(i), picture->pal->colors[static_cast<std::size_t>(i)]) << i;
    EXPECT_FALSE(pack::read_window_pages_layout(R"({"menu": {"green": "tin"}})",
                                                "layouts/window_pages.json", &names));
}

TEST(own_colours, a_sequences_picture_that_brings_no_colours_keeps_those_of_the_one_before) {
    const auto first = shades(100, 50, 200), second = shades(100, 50, 239);
    const auto read = sequence::read_sequence(
        R"({"space": [160, 100], "steps": [{"picture": "a"},
            {"text": "AB", "x": 2, "y": 70, "colour": "gold"}, {"wait": 1}, {"clear": 0},
            {"picture": "b", "colours": false}, {"input": 0}]})",
        "sequences/a.json", &names);
    ASSERT_TRUE(read) << read.error().message;
    sequence::sequence_screen screen(
        "s", *read, [&](std::string_view name) { return name == "a" ? first : second; });
    const input::bindings bindings;
    const input::input_state input(bindings);
    const auto font = letters();
    const ui::theme colours;
    render::indexed_renderer r(read->space);
    ui::screen_context ctx{r, input, font, colours};
    static_cast<void>(screen.update(ctx));
    screen.draw(ctx);
    EXPECT_GT(count_of(r.screen_image(), gold), 0);
    for (int i = 0; i < 3; ++i)
        static_cast<void>(screen.update(ctx));
    screen.draw(ctx);
    const auto& frame = r.screen_image();
    for (int y = 0; y < 50; ++y)
        for (int x = 0; x < 100; ++x)
            ASSERT_EQ(seen(frame, x, y), seen(*second, x, y)) << x << ", " << y;
}

TEST(own_colours, the_menus_words_that_fade_have_an_entry_the_picture_does_not_show) {
    for (const int used : {230, 239}) {
        const auto picture = shades(160, 100, used);
        picture->pal->colors[7] = gold; // (which the picture shows)
        auto layout = *pack::read_window_pages_layout(
            R"({"backdrop": "p", "space": [160, 100], "window": [0, 0, 160, 100],
                "menu": {"green": "gold"}})",
            "layouts/window_pages.json", &names);
        auto palette = *picture->pal;
        const auto placed = screens::place_window_colours(layout, palette, nullptr, {}, picture);
        EXPECT_TRUE(placed.menu_own);
        EXPECT_EQ(palette.colors[static_cast<std::size_t>(layout.menu.green)], gold);
        // (Where there is no such entry the page may not change the one it has.)
        EXPECT_EQ(placed.menu_alone, used == 230);
        EXPECT_EQ(layout.menu.green > used, placed.menu_alone);
    }
}

TEST(own_colours, a_room_draws_its_captions_and_boxes_in_them_with_its_people_as_they_are) {
    for (const bool full : {true, false}) {
        test_rooms::full_colour_room room(1);
        room.font = letters();
        auto& d = room.screen->room();
        room::caption c;
        c.text = "A", c.x = 60, c.y = 2, c.colour = ui::own_colour(gold);
        ASSERT_TRUE(d.add_caption(c));
        room::line said;
        said.text = "B";
        said.at = std::pair{70, 60};
        said.look.panel = ui::own_colour(rust);
        said.until = 1000;
        ASSERT_TRUE(d.say(said));
        std::unique_ptr<render::renderer> r;
        if (full)
            r = std::make_unique<render::two_plane_renderer>(1, test_rooms::room_space);
        else
            r = std::make_unique<render::indexed_renderer>(test_rooms::room_space);
        room.draw(*r);
        const auto& frame = r->screen_image();
        EXPECT_GT(count_of(frame, gold), 0) << full;
        EXPECT_GT(count_of(frame, rust), 0) << full;
        EXPECT_EQ(seen(frame, 45, 25), (content::rgb{10, 200, 10})) << full;
    }
}

TEST(own_colours, a_form_puts_them_where_neither_its_skin_nor_its_items_are_drawn) {
    const auto sheet = shades(16, 16, 200);
    screens::form_sources from;
    from.pictures = [&](std::string_view) { return sheet; };
    from.names = std::make_shared<const ui::colour_names>(names);
    screens::form_look_asked asked;
    asked.keys = nlohmann::json::parse(
        R"({"palette": "p", "theme": {"button": "gold"},
            "skin": {"looks": {"button": {"normal": {"picture": "p", "cut": [0, 0, 16, 16],
                     "border": 4, "tint": {"7": [151, 71, 41]}}}}}})");
    std::bitset<256> icon;
    icon.set(239);
    const auto look = screens::read_form_look(asked, from, icon);
    ASSERT_TRUE(look) << look.error().message;
    const auto& pal = look->palette->pal->colors;
    EXPECT_TRUE(std::ranges::find(pal, gold) != pal.end());
    EXPECT_EQ(pal[239], sheet->pal->colors[239]) << "an item's picture is drawn in it";
    // Each pixel of the button's picture is as it was, but for the entry that is tinted.
    std::map<content::rgb, int, decltype([](const content::rgb& a, const content::rgb& b) {
                 return std::tuple(a.r, a.g, a.b) < std::tuple(b.r, b.g, b.b);
             })>
        want, got;
    for (const auto p : sheet->pixels)
        ++want[p == 7 ? rust : sheet->pal->colors[p]];
    for (const auto& part : look->look.looks.looks.at("button")[0].picture->parts)
        for (const auto p : part.pixels)
            ++got[pal[p]];
    EXPECT_TRUE(got == want);
}

/// (The skin's pictures leave no entry to put a colour in.)
TEST(own_colours, a_form_in_true_colour_draws_them_and_its_scheme_with_its_palette_as_it_was) {
    const auto sheet = shades(16, 16, 255);
    screens::form_sources from;
    from.pictures = [&](std::string_view) { return sheet; };
    from.names = std::make_shared<const ui::colour_names>(names);
    from.space = {160, 100};
    const auto form = nlohmann::json::parse(
        R"({"kind": "form", "palette": "p", "scheme": "ember", "area": [0, 0, 160, 100],
            "theme": {"background": "gold"},
            "skin": {"looks": {
                "button": {"normal": {"picture": "p", "cut": [0, 0, 16, 16], "border": 4,
                                      "tint": {"7": [151, 71, 41], "8": -1, "9": 12}}},
                "tab": {"normal": {"picture": "p", "cut": [0, 0, 16, 16], "border": 4}},
                "words": {"normal": {"text": [1, 2, 250]}}}},
            "items": [{"words": "Hello"}, {"button": "Go", "at": [20, 40, 16, 16]}]})");
    const input::bindings bindings;
    const input::input_state input(bindings);
    const auto font = letters();
    const ui::theme colours;
    for (const bool full : {true, false}) {
        from.in_full_colour = full;
        screens::form_view view(from);
        const auto shown = view.show(form);
        ASSERT_TRUE(shown) << shown.error().message;
        const auto& look = view.look();
        EXPECT_TRUE(look.own_colours);
        EXPECT_EQ(look.left_out.empty(), full);
        if (full) {
            EXPECT_EQ(look.palette, sheet);
            EXPECT_EQ(look.look.looks.look("panel", "", ui::control_state::normal).fill,
                      ui::theme_as_it_is({.name = "ember"}).at("panel"));
        }
        render::two_plane_renderer r(1, {160, 100});
        r.set_draws_own_colours(full);
        ui::install_ui_palette(r);
        ui::screen_context ctx{r, input, font, colours};
        view.settle(ctx);
        view.draw(ctx);
        const auto& frame = r.screen_image();
        EXPECT_EQ(count_of(frame, gold) > 0, full);
        EXPECT_EQ(count_of(frame, {1, 2, 250}) > 0, full);
        if (!full)
            continue;
        // (The button's picture is at its own size; its words are in the middle of it.)
        for (int x = 0; x < 16; ++x) {
            const int entry = sheet->pixels[static_cast<std::size_t>(x)];
            const auto want = entry == 7   ? rust
                              : entry == 8 ? gold
                                           : sheet->pal->colors[entry == 9 ? 12 : entry];
            EXPECT_EQ(seen(frame, 20 + x, 40), want) << entry;
        }
    }
}

TEST(own_colours, a_form_with_none_keeps_its_palette_and_one_with_a_wrong_name_is_refused) {
    const auto sheet = shades(16, 16, 200);
    screens::form_sources from;
    from.pictures = [&](std::string_view) { return sheet; };
    from.names = std::make_shared<const ui::colour_names>(names);
    screens::form_look_asked asked;
    asked.keys = nlohmann::json::parse(R"({"palette": "p", "theme": {"button": 9}})");
    const auto look = screens::read_form_look(asked, from);
    ASSERT_TRUE(look) << look.error().message;
    EXPECT_EQ(look->palette, sheet);
    asked.keys["theme"]["button"] = "tin";
    EXPECT_FALSE(screens::read_form_look(asked, from));
}
