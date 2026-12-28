// The talk page's boxes on their own (words, answers, a menu's lines), and the boxes a pack lays
// out for its 3D scenes in `layouts/boxes.json`.
#include "games/common/screens/default_pages.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/talk_boxes.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/supply/boxes_layout_json.h"
#include "render/indexed_renderer.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

/// A font whose every printable letter is a block two columns wide and three rows high.
content::font block_font() {
    content::font font;
    font.first_char = 32;
    font.glyph_count = 95;
    font.height = 3;
    font.fixed_width = 3;
    font.glyphs.assign(95, std::vector<std::uint8_t>{0xC0, 0xC0, 0xC0});
    font.glyphs[0] = {0, 0, 0}; // (a space is blank)
    return font;
}

/// Feeds the pointer to (x, y) as a move (from a place beside it first, so that it is seen to
/// move).
void move_to(input::input_state& in, int x, int y) {
    in.handle({input::input_event::kind::pointer, {}, false, x + 1, y});
    in.end_tick();
    in.handle({input::input_event::kind::pointer, {}, false, x, y});
}

void press(input::input_state& in, const char* code) {
    in.handle({input::input_event::kind::button, code, true, 0, 0});
    in.handle({input::input_event::kind::button, code, false, 0, 0});
}

std::vector<ui::menu::item> answers(int n, int dimmed = -1) {
    std::vector<ui::menu::item> out;
    for (int i = 0; i < n; ++i)
        out.push_back({"ANSWER " + std::to_string(i), i != dimmed});
    return out;
}

ui::answer_list_look three_rows() {
    ui::answer_list_look look;
    look.x = 10, look.y = 20, look.w = 200, look.rows = 3, look.button_h = 12, look.step = 14;
    return look;
}

} // namespace

TEST(answer_list, the_keys_scroll_the_buttons_shown_past_the_last_row) {
    const auto b = ui::default_bindings();
    input::input_state in(b);
    ui::answer_list list;
    list.set_items(answers(7));
    const auto look = three_rows();
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    const auto first = [&] { return list.place(r, font, look).first; };
    EXPECT_EQ(first(), 0);
    for (int k = 1; k <= 3; ++k) {
        press(in, "key:down");
        EXPECT_EQ(list.handle(in), ui::menu::result::none);
        in.end_tick();
    }
    EXPECT_EQ(list.selected(), 3);
    EXPECT_EQ(first(), 1); // (Down past the last row moves the window on one)
    press(in, "key:return");
    EXPECT_EQ(list.handle(in), ui::menu::result::chosen);
}

TEST(answer_list, the_wheel_moves_three_and_a_click_takes_only_an_answer_that_can_be_taken) {
    const auto b = ui::default_bindings();
    input::input_state in(b);
    ui::answer_list list;
    list.set_items(answers(9, 1));
    const auto look = three_rows();
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    const auto at = [&] { return list.place(r, font, look); };
    int chosen = -1;
    press(in, "mouse:wheel_down");
    EXPECT_FALSE(list.point(in, at(), chosen));
    in.end_tick();
    EXPECT_EQ(list.selected(), 3);
    press(in, "mouse:wheel_up");
    list.point(in, at(), chosen);
    in.end_tick();
    EXPECT_EQ(list.selected(), 0);
    // A click on the dimmed second answer takes nothing, and leaves the cursor where it was.
    const auto second = at().band(1);
    move_to(in, second.x + 5, second.y + 2);
    in.end_tick();
    press(in, "mouse:left");
    EXPECT_TRUE(list.point(in, at(), chosen));
    in.end_tick();
    EXPECT_EQ(chosen, -1);
    EXPECT_EQ(list.selected(), 0);
    // A click on the third takes it.
    const auto third = at().band(2);
    move_to(in, third.x + 5, third.y + 2);
    in.end_tick();
    press(in, "mouse:left");
    EXPECT_TRUE(list.point(in, at(), chosen));
    EXPECT_EQ(chosen, 2);
    in.end_tick();
    // A click on the scroll bar's lower arrow moves the list on three, as a notch does.
    const auto down = at().bar.down();
    move_to(in, down.x + down.w / 2, down.y + down.h / 2);
    in.end_tick();
    chosen = -1;
    press(in, "mouse:left");
    EXPECT_TRUE(list.point(in, at(), chosen));
    EXPECT_EQ(chosen, -1);
    EXPECT_EQ(list.selected(), 5);
}

TEST(answer_list, a_pointer_at_rest_over_a_button_chooses_nothing) {
    const auto b = ui::default_bindings();
    input::input_state in(b);
    ui::answer_list list;
    list.set_items(answers(3));
    const auto look = three_rows();
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    const auto at = [&] { return list.place(r, font, look); };
    // (The pointer is first seen over the third button: that is no move.)
    const auto third = at().band(2);
    in.handle({input::input_event::kind::pointer, {}, false, third.x + 5, third.y + 2});
    int chosen = -1;
    EXPECT_FALSE(list.point(in, at(), chosen));
    in.end_tick();
    EXPECT_FALSE(list.point(in, at(), chosen));
    EXPECT_EQ(list.selected(), 0);
    // Moved over it, it chooses it.
    move_to(in, third.x + 6, third.y + 2);
    list.point(in, at(), chosen);
    EXPECT_EQ(list.selected(), 2);
    EXPECT_EQ(chosen, -1);
}

TEST(answer_list, the_menu_is_as_wide_as_its_longest_answer_and_never_narrower_than_the_least) {
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    ui::answer_list list;
    auto look = three_rows();
    look.inset = 2, look.least_w = 40;
    list.set_items({{"YES"}, {"NO"}});
    auto at = list.place(r, font, look);
    EXPECT_EQ(at.area.w, 40) << "three letters are not made a sliver to point at";
    EXPECT_FALSE(at.bar.needed());
    list.set_items({{"YES"}, {"A LONGER ANSWER"}});
    at = list.place(r, font, look);
    EXPECT_EQ(at.area.w, r.text_width(font, "A LONGER ANSWER") + 2 * look.lead() + 2 * look.inset);
    EXPECT_EQ(at.area.h, 2 * look.inset + look.step + look.button_h);
    // In the room there is it stands at the left, in the middle or at the right.
    EXPECT_EQ(at.area.x, 10);
    look.stands = ui::box_align::centre;
    EXPECT_EQ(list.place(r, font, look).area.x, 10 + (200 - at.area.w) / 2);
    look.stands = ui::box_align::right;
    EXPECT_EQ(list.place(r, font, look).area.x, 10 + 200 - at.area.w);
    look.foot = 150;
    EXPECT_EQ(list.place(r, font, look).area.y, 150 - at.area.h) << "its foot on the line given";
}

TEST(answer_list, a_long_answer_goes_on_in_more_lines_of_a_taller_button) {
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    ui::answer_list list;
    auto look = three_rows();
    look.w = 100, look.row = 5, look.text = 3;
    list.set_items({{"SHORT"}, {"THIS ANSWER IS MUCH TOO LONG FOR ONE LINE OF IT"}, {"END"}});
    const auto at = list.place(r, font, look);
    EXPECT_LE(at.area.w, 100);
    ASSERT_EQ(at.bands.size(), 3u);
    EXPECT_EQ(at.band(0).h, look.button_h);
    EXPECT_GE(at.band(1).h, look.button_h + look.row);
    EXPECT_GE(at.band(2).y, at.band(1).y + at.band(1).h) << "the next is under it";
    // Every letter is inside its button.
    r.clear({}, 0);
    look.button = look.frame = look.highlight = look.panel = -1, look.highlight_text = look.colour;
    list.draw(r, font, list.place(r, font, look));
    int lit = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x)
            if (r.get_pixel({}, x, y) != 0) {
                ++lit;
                EXPECT_TRUE(ui::inside(at.band(0), x, y) || ui::inside(at.band(1), x, y) ||
                            ui::inside(at.band(2), x, y))
                    << x << "," << y;
            }
    EXPECT_GT(lit, 0);
}

TEST(answer_list, answers_taller_than_their_room_are_scrolled_to_with_a_bar_beside_the_buttons) {
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    ui::answer_list list;
    auto look = three_rows();
    look.rows = 9, look.most_h = 60, look.inset = 2;
    list.set_items(answers(9));
    for (int i = 0; i < 9; ++i) {
        list.select(i);
        const auto at = list.place(r, font, look);
        EXPECT_LE(at.area.h, 60);
        ASSERT_TRUE(at.bar.needed());
        EXPECT_GE(i, at.first);
        EXPECT_LT(i, at.first + static_cast<int>(at.bands.size())) << "the chosen one is shown";
        EXPECT_LE(at.bar.area.x + at.bar.area.w, at.band(0).x);
        EXPECT_GE(at.bar.area.x, at.area.x);
    }
    look.arrows_right = true;
    const auto at = list.place(r, font, look);
    EXPECT_GE(at.bar.area.x, at.band(0).x + at.band(0).w) << "on the side the look says";
    EXPECT_LE(at.bar.area.x + at.bar.area.w, at.area.x + at.area.w);
}

TEST(answer_list, it_is_drawn_in_the_colours_of_a_theme_of_controls) {
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    ui::answer_list list;
    list.set_items(answers(2));
    const ui::control_theme theme{{"panel", 11},       {"panel_edge", 12}, {"button", 13},
                                  {"button_edge", 14}, {"focus", 15},      {"focus_edge", 16},
                                  {"mark", 17}};
    auto look = three_rows();
    look.inset = 3;
    const auto at = list.place(r, font, ui::dressed(look, theme));
    list.draw(r, font, at);
    const auto pixel = [&](int x, int y) { return static_cast<int>(r.get_pixel({}, x, y)); };
    EXPECT_EQ(pixel(at.area.x, at.area.y), 12);
    EXPECT_EQ(pixel(at.area.x + 1, at.area.y + 1), 11);
    EXPECT_EQ(pixel(at.band(0).x, at.band(0).y), 16);
    EXPECT_EQ(pixel(at.band(0).x + at.band(0).w - 2, at.band(0).y + 1), 15);
    EXPECT_EQ(pixel(at.band(1).x, at.band(1).y), 14);
    EXPECT_EQ(pixel(at.band(1).x + at.band(1).w - 2, at.band(1).y + 1), 13);
    int marks = 0;
    for (int y = at.band(0).y; y < at.band(0).y + at.band(0).h; ++y)
        for (int x = at.band(0).x; x < at.band(0).x + look.lead(); ++x)
            marks += pixel(x, y) == 17;
    EXPECT_GT(marks, 0) << "the chosen one is marked, not only coloured";
}

TEST(answer_list, the_answers_shown_stay_under_the_pointer_until_the_choice_leaves_them) {
    const auto b = ui::default_bindings();
    input::input_state in(b);
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    ui::answer_list list;
    list.set_items(answers(9));
    const auto look = three_rows();
    const auto at = [&] { return list.place(r, font, look); };
    int chosen = -1;
    // Two notches down: the seventh answer is the last of three shown.
    for (int i = 0; i < 2; ++i) {
        press(in, "mouse:wheel_down");
        list.point(in, at(), chosen);
        in.end_tick();
    }
    ASSERT_EQ(list.selected(), 6);
    ASSERT_EQ(at().first, 4);
    // The pointer over the first shown chooses it, and it stays where it is however long.
    const auto top = at().band(0);
    move_to(in, top.x + 5, top.y + 2);
    for (int i = 0; i < 4; ++i) {
        list.point(in, at(), chosen);
        in.end_tick();
        EXPECT_EQ(list.selected(), 4);
        EXPECT_EQ(at().first, 4);
    }
    press(in, "mouse:left");
    list.point(in, at(), chosen);
    in.end_tick();
    EXPECT_EQ(chosen, 4) << "the answer that was under the pointer";
    // Up out of the window moves it by one.
    press(in, "key:up");
    list.point(in, at(), chosen);
    list.handle(in);
    in.end_tick();
    EXPECT_EQ(at().first, 3);
    list.set_items(answers(9));
    EXPECT_EQ(at().first, 0) << "another list begins at its top";
}

TEST(answer_list, a_box_too_narrow_for_its_padding_still_has_buttons) {
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    ui::answer_list list;
    list.set_items(answers(9));
    for (const int w : {1, 12, 40, 200})
        for (const int pad : {0, 9, 4096}) {
            auto look = three_rows();
            look.w = w, look.pad = pad, look.inset = 2;
            const auto at = list.place(r, font, look);
            ASSERT_FALSE(at.bands.empty());
            for (const auto& band : at.bands) {
                EXPECT_GT(band.w, 0) << w << " " << pad;
                EXPECT_GE(band.x, at.area.x) << w << " " << pad;
                EXPECT_LE(band.x + band.w, at.area.x + at.area.w) << w << " " << pad;
            }
        }
}

TEST(answer_list, words_cut_short_and_their_dots_stay_in_the_button) {
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    r.clear({}, 0);
    ui::answer_list_look look = three_rows();
    look.button = look.greyed = look.frame = -1;
    const render::rect area{20, 20, 60, 12};
    ui::draw_answer(r, font, look, area, {"NNNNNNNNNNNNNN", "MORE"}, false, true);
    int lit = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x)
            if (r.get_pixel({}, x, y) != 0) {
                ++lit;
                EXPECT_TRUE(ui::inside(area, x, y)) << x << "," << y;
            }
    EXPECT_GT(lit, 0);
}

TEST(answer_list, one_that_cannot_be_taken_is_drawn_on_the_greyed_fill_though_it_is_chosen) {
    const auto font = block_font();
    render::indexed_renderer r({320, 200});
    auto look = three_rows();
    look.highlight = 15, look.greyed = 16, look.button = 17;
    const render::rect area{20, 20, 60, 12};
    const auto fill = [&](bool chosen, bool enabled) {
        ui::draw_answer(r, font, look, area, {"A"}, chosen, enabled);
        return static_cast<int>(r.get_pixel({}, area.x + area.w - 2, area.y + 1));
    };
    EXPECT_EQ(fill(true, true), 15);
    EXPECT_EQ(fill(false, true), 17);
    EXPECT_EQ(fill(true, false), 16);
    EXPECT_EQ(fill(false, false), 16);
}

TEST(answer_list, a_box_that_gives_some_colours_can_be_read) {
    content::palette palette;
    for (std::size_t i = 0; i < 256; ++i)
        palette.colors[i] = {static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i),
                             static_cast<std::uint8_t>(i)};
    const auto apart = [&](int a, int b) {
        return ui::contrast(palette.colors[static_cast<std::size_t>(a)],
                            palette.colors[static_cast<std::size_t>(b)]);
    };
    const auto scheme = ui::dressed(three_rows(), ui::theme_in({}, palette));
    ui::box_record box;
    box.kind = ui::box_kind::answers;
    // Pale buttons under the scheme's pale words: the words are changed, not the buttons.
    box.button = 230;
    auto look = ui::recoloured(scheme, box, palette);
    EXPECT_EQ(look.button, 230);
    EXPECT_GE(apart(look.colour, 230), 450);
    EXPECT_GE(apart(look.dim, look.greyed), 300);
    // Dark words alone: the buttons are changed.
    box = {};
    box.colour = 20;
    look = ui::recoloured(scheme, box, palette);
    EXPECT_EQ(look.colour, 20);
    EXPECT_GE(apart(20, look.button), 450);
    // The chosen button, by its fill or by its words; its mark too.
    box = {};
    box.highlight = 240;
    look = ui::recoloured(scheme, box, palette);
    EXPECT_GE(apart(look.highlight_text, 240), 450);
    EXPECT_GE(apart(look.mark, 240), 300);
    box = {};
    box.highlight_text = 10;
    look = ui::recoloured(scheme, box, palette);
    EXPECT_GE(apart(10, look.highlight), 450);
    // Both given: as the box says.
    box = {};
    box.colour = 100, box.button = 101;
    look = ui::recoloured(scheme, box, palette);
    EXPECT_EQ(look.colour, 100);
    EXPECT_EQ(look.button, 101);
    // No panel, and no edge left standing where it was.
    box = {};
    box.panel = -1;
    look = ui::recoloured(scheme, box, palette);
    EXPECT_EQ(look.panel, -1);
    EXPECT_EQ(look.panel_edge, -1);
}

TEST(page_scheme, the_games_own_colours_are_found_in_the_palette_of_the_page) {
    content::palette palette;
    for (std::size_t i = 0; i < 256; ++i)
        palette.colors[i] = {static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i),
                             static_cast<std::uint8_t>(i)};
    palette.colors[9] = {250, 170, 40};
    ui::page_scheme scheme;
    const auto plain = ui::theme_in(scheme, palette);
    EXPECT_EQ(plain, ui::scheme_theme(ui::default_scheme, palette));
    scheme.own = {{"focus_edge", content::rgb{250, 170, 40}},
                  {"button", std::nullopt},
                  {"panel", std::nullopt},
                  {"nonsense", content::rgb{1, 2, 3}}};
    const auto own = ui::theme_in(scheme, palette);
    EXPECT_EQ(own.find("focus_edge")->second, 9);
    EXPECT_EQ(own.find("button")->second, -1);
    EXPECT_EQ(own.find("panel")->second, plain.find("panel")->second)
        << "a menu over a picture has its panel";
    EXPECT_FALSE(own.contains("nonsense"));
    // Words that could not be read on their ground are the scheme's again.
    scheme.own = {
        {"focus_text", palette.colors[static_cast<std::size_t>(plain.find("focus")->second)]}};
    EXPECT_EQ(ui::theme_in(scheme, palette).find("focus_text")->second,
              plain.find("focus_text")->second);
}

TEST(words_box, with_no_panel_and_no_frame_it_draws_nothing_but_its_letters) {
    const auto font = block_font();
    render::indexed_renderer r({200, 100});
    r.clear({}, 0);
    ui::words_box box;
    ui::words_box_look look;
    look.area = {20, 10, 120, 60};
    look.panel = -1, look.frame = -1;
    look.row = 4, look.text = 3, look.pad = 2;
    const std::string said = "SAY IT ONCE AND SAY IT AGAIN";
    box.draw(r, font, look, "WHO", std::optional<std::string_view>(said));
    // Every lit pixel is a letter's: inside a line of words, never on the panel or its frame.
    int lit = 0;
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 200; ++x) {
            if (r.get_pixel({}, x, y) == 0)
                continue;
            ++lit;
            const int line = (y - (10 + 2)) / 4;
            EXPECT_GE(x, 20 + 2 + 1) << x << "," << y;
            EXPECT_LT(x, 20 + 120 - 2) << x << "," << y;
            EXPECT_GE(y, 10 + 2) << x << "," << y;
            EXPECT_LT((y - (10 + 2)) - line * 4, 3) << x << "," << y << " (between lines)";
        }
    EXPECT_GT(lit, 0);
}

TEST(words_box, the_pages_turn_and_are_held_to_the_words) {
    const auto font = block_font();
    render::indexed_renderer r({200, 100});
    ui::words_box box;
    ui::words_box_look look;
    look.area = {0, 0, 40, 20};
    look.row = 4, look.text = 3, look.pad = 1, look.speaker = false;
    std::string said;
    for (int i = 0; i < 40; ++i)
        said += "WORD ";
    const auto b = ui::default_bindings();
    input::input_state in(b);
    for (int i = 0; i < 50; ++i) {
        press(in, "key:right");
        box.handle(in);
        in.end_tick();
    }
    box.draw(r, font, look, "", std::optional<std::string_view>(said));
    const int last = box.page();
    EXPECT_GT(last, 1);
    press(in, "key:left");
    box.handle(in);
    box.draw(r, font, look, "", std::optional<std::string_view>(said));
    EXPECT_EQ(box.page(), last - 1);
    box.first_page();
    EXPECT_EQ(box.page(), 0);
}

TEST(menu_list, the_pointer_takes_only_the_line_under_it) {
    const auto b = ui::default_bindings();
    input::input_state in(b);
    ui::menu_list list;
    list.set_items(answers(3, 1));
    ui::menu_list_look look;
    look.x = 50, look.y = 40, look.width = 60, look.step = 10;
    EXPECT_EQ(list.line_at(look, 60, 40 + 25), 2);
    EXPECT_FALSE(list.line_at(look, 200, 45));
    move_to(in, 60, 40 + 15); // (the second line, which cannot be chosen)
    EXPECT_FALSE(list.point(in, look).clicked);
    EXPECT_EQ(list.selected(), 0);
    in.end_tick();
    press(in, "mouse:left");
    const auto off = list.point(in, look);
    EXPECT_TRUE(off.clicked);
    in.end_tick();
    move_to(in, 300, 300);
    in.end_tick();
    press(in, "mouse:left");
    const auto nothing = list.point(in, look);
    EXPECT_TRUE(nothing.clicked);
    EXPECT_FALSE(nothing.line);
}

TEST(menu_list, more_lines_than_its_rows_are_scrolled_by_the_wheel_the_bar_and_the_keys) {
    const auto b = ui::default_bindings();
    input::input_state in(b);
    ui::menu_list list;
    list.set_items(answers(10, 3));
    ui::menu_list_look look;
    look.x = 50, look.y = 40, look.width = 60, look.step = 12, look.rows = 4;
    const core::layout_space space{320, 200};
    const auto turn = [&](const char* code) {
        press(in, code);
        EXPECT_FALSE(list.point(in, look, space).clicked);
        in.end_tick();
    };
    EXPECT_EQ(list.first_shown(look), 0);
    // A notch down moves the lines three; the choice, gone from them, goes to the first of those
    // shown that can be chosen (the fourth cannot).
    turn("mouse:wheel_down");
    EXPECT_EQ(list.first_shown(look), 3);
    EXPECT_EQ(list.selected(), 4);
    EXPECT_EQ(list.line_at(look, 60, 45), 3) << "the first line shown";
    EXPECT_FALSE(list.line_at(look, 60, 40 + 4 * 12 + 2)) << "below the last";
    turn("mouse:wheel_down");
    turn("mouse:wheel_down");
    EXPECT_EQ(list.first_shown(look), 6) << "no further than the last line";
    EXPECT_FALSE(list.scrolling(look, space).below());
    turn("mouse:wheel_up");
    EXPECT_EQ(list.first_shown(look), 3);
    // The keys bring the choice back among the lines shown.
    list.select(0);
    EXPECT_EQ(list.first_shown(look), 0);
    turn("key:pagedown");
    EXPECT_EQ(list.first_shown(look), 4);
    // The bar: beside the lines, on none of them, its arrows a notch each.
    const auto bar = list.scrolling(look, space);
    ASSERT_TRUE(bar.needed());
    EXPECT_LE(bar.area.x + bar.area.w, look.x);
    move_to(in, bar.up().x + 1, bar.up().y + 1);
    press(in, "mouse:left");
    const auto on = list.point(in, look, space);
    EXPECT_TRUE(on.clicked);
    EXPECT_FALSE(on.line) << "a click on the bar chooses no line";
    in.end_tick();
    EXPECT_EQ(list.first_shown(look), 1);
    // A click in the tick of a notch takes the line last drawn under the pointer, and the notch is
    // passed over; two notches in a tick are two.
    move_to(in, 60, 40 + 12 + 2);
    list.point(in, look, space);
    in.end_tick();
    press(in, "mouse:wheel_down"), press(in, "mouse:left");
    const auto taken = list.point(in, look, space);
    in.end_tick();
    EXPECT_EQ(taken.line, 2);
    EXPECT_EQ(list.first_shown(look), 1);
    press(in, "mouse:wheel_down"), press(in, "mouse:wheel_down");
    EXPECT_FALSE(list.point(in, look, space).clicked);
    in.end_tick();
    EXPECT_EQ(list.first_shown(look), 6);
    // Drawn: the lines from the first shown, and the bar's thumb.
    render::indexed_renderer r(space);
    list.draw(r, block_font(), look, space);
    const auto thumb = list.scrolling(look, space).thumb();
    EXPECT_EQ(r.pixels(0)[static_cast<std::size_t>(thumb.y * space.width + thumb.x)],
              look.colours.highlight);
    // Lines that fit have no bar, and the wheel leaves them.
    list.set_items(answers(4));
    list.select(0);
    EXPECT_FALSE(list.scrolling(look, space).needed());
    turn("mouse:wheel_down");
    EXPECT_EQ(list.first_shown(look), 0);
    EXPECT_EQ(list.selected(), 0);
}

// -------------------------------------------------------------------------------- the scroll bar

TEST(scroll_bar, its_arrows_and_thumb_say_what_is_shown_and_take_their_clicks) {
    ui::scroll_bar bar{{100, 20, 9, 80}, 0, 5, 20};
    ASSERT_TRUE(bar.needed());
    EXPECT_FALSE(bar.above());
    EXPECT_TRUE(bar.below());
    EXPECT_EQ(bar.thumb().y, bar.track().y);
    EXPECT_EQ(bar.press(104, 21), 0) << "nothing above";
    EXPECT_EQ(bar.press(104, 98), 1);
    EXPECT_EQ(bar.press(104, 85), 2) << "below the thumb";
    EXPECT_EQ(bar.press(99, 98), 0) << "beside the bar";
    int last = bar.thumb().y;
    for (bar.first = 1; bar.first < 15; ++bar.first) {
        const auto t = bar.thumb(), track = bar.track();
        EXPECT_GE(t.y, last);
        EXPECT_GT(t.y, track.y) << "off the top, as there is more above";
        EXPECT_LT(t.y + t.h, track.y + track.h) << "off the bottom, as there is more below";
        last = t.y;
    }
    EXPECT_FALSE(bar.below());
    EXPECT_EQ(bar.thumb().y + bar.thumb().h, bar.track().y + bar.track().h);
    EXPECT_EQ(bar.press(104, 21), -1);
    EXPECT_EQ(bar.press(104, 35), -2);
    EXPECT_EQ(bar.press(104, 98), 0) << "nothing below";
    bar.count = 5, bar.first = 0;
    EXPECT_FALSE(bar.needed());
    EXPECT_FALSE(bar.on(104, 21));
}

// ------------------------------------------------------------------------ layouts/boxes.json

TEST(boxes_layout, the_boxes_are_read_and_put_where_the_file_says) {
    const auto read = supply::read_boxes_layout(R"({
        "words": {"x": 40, "y": 520, "w": 560, "h": 150, "panel": -1, "frame": 246, "align": "centre",
                  "speaker": false, "font": "body"},
        "answers": {"x": 640, "y": 520, "w": 600, "rows": 4, "button_h": 28, "step": 34, "arrows": "right", "panel": 9},
        "menu": {"x": 900, "y": 80, "width": 300, "step": 30, "bar_top": 2, "bar_height": 20, "highlight": 14},
        "corner": {"kind": "words", "x": 20, "y": 20, "w": 300, "h": 60}})",
                                                "layouts/boxes.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->boxes.size(), 4u);
    ASSERT_NE(read->find("corner"), nullptr);
    EXPECT_EQ(read->find("corner")->kind, ui::box_kind::words);
    EXPECT_EQ(read->find("words")->font, "body");
    // Laid over the default talk page's own boxes, the boxes are where the file puts them; what
    // it leaves out is the page's.
    content::font font = block_font();
    const auto m = screens::default_metrics_for({1280, 720, true}, font);
    const auto g = screens::default_talk_geometry_for(m, 6);
    const auto words = ui::apply(g.words_look(m, {}), *read->find("words"));
    EXPECT_EQ(words.area.x, 40);
    EXPECT_EQ(words.area.h, 150);
    EXPECT_EQ(words.panel, -1);
    EXPECT_EQ(words.align, ui::box_align::centre);
    EXPECT_FALSE(words.speaker);
    EXPECT_EQ(words.pad, m.pad);
    const auto buttons = ui::apply(g.answers_look(m), *read->find("answers"));
    ui::answer_list list;
    list.set_items(answers(6));
    render::indexed_renderer r({1280, 720});
    const auto at = list.place(r, font, buttons);
    EXPECT_EQ(at.area.x, 640) << "at the corner given, not in the middle";
    EXPECT_EQ(at.area.y, 520);
    EXPECT_LE(at.area.w, 600) << "as wide as its words need, at most the width given";
    EXPECT_EQ(at.band(1).y - at.band(0).y, 34);
    EXPECT_EQ(at.band(0).h, 28);
    EXPECT_GT(at.bar.area.x, at.band(0).x);
    EXPECT_EQ(buttons.rows, 4);
    EXPECT_EQ(buttons.panel, 9);
    const auto lines = ui::apply(ui::menu_list_look{}, *read->find("menu"));
    EXPECT_EQ(lines.bar_of(1).y, 80 + 30 + 2);
    EXPECT_EQ(lines.bar_of(1).h, 20);
    EXPECT_EQ(lines.colours.highlight, 14);
    // A scene's box over the pack's: key by key where of one kind, the later one where not.
    const auto over = supply::read_boxes_layout(
        R"({"words": {"y": 10}, "corner": {"kind": "menu", "x": 5}})", "scenes/3d/a.json");
    ASSERT_TRUE(over);
    const auto both = ui::lay_over(*read, *over);
    EXPECT_EQ(both.find("words")->y, 10);
    EXPECT_EQ(both.find("words")->x, 40);
    EXPECT_EQ(both.find("corner")->kind, ui::box_kind::menu);
    EXPECT_FALSE(both.find("corner")->w);
}

TEST(boxes_layout, a_wrong_box_is_refused_with_its_name_and_key) {
    const auto refused = [](const char* text, const char* words) {
        const auto read = supply::read_boxes_layout(text, "layouts/boxes.json");
        ASSERT_FALSE(read) << text;
        EXPECT_NE(read.error().message.find(words), std::string::npos) << read.error().message;
        EXPECT_NE(read.error().message.find("layouts/boxes.json"), std::string::npos);
    };
    refused("[1]", "an object of boxes");
    refused("{", "not JSON");
    refused(R"({"corner": {"x": 1}})", "'kind' is needed");
    refused(R"({"corner": {"kind": "window"}})", "'kind' must be");
    refused(R"({"words": {"kind": "menu"}})", "'kind' must be \"words\"");
    refused(R"({"Big": {"kind": "words"}})", "a box's name");
    refused(R"({"words": {"rows": 3}})", "nothing called 'rows'");
    refused(R"({"menu": {"panel": 3}})", "nothing called 'panel'");
    refused(R"({"answers": {"button_h": 20, "step": 10}})", "'step' must be at least");
    refused(R"({"menu": {"step": 10, "bar_height": 11}})", "'bar_height'");
    refused(R"({"words": {"panel": -2}})", "'panel' must be a whole number from -1 to 255");
    refused(R"({"words": {"x": -1}})", "'x'");
    refused(R"({"answers": {"w": 20}})", "'w' is 20, which leaves the answers no room");
    refused(R"({"answers": {"w": 100, "padding": 20}})", "write \"w\": 112 or more");
    refused(R"({"answers": {"rows": 0}})", "'rows'");
    refused(R"({"answers": {"arrows": "up"}})", "'arrows'");
    refused(R"({"words": {"align": "middle"}})", "'align'");
    refused(R"({"words": {"font": "../x"}})", "'font'");
    // A record of its own (a script's box) takes the keys of the kind it is asked as.
    EXPECT_TRUE(supply::read_box(nlohmann::json::parse(R"({"x": 3, "rows": 2})"),
                                 ui::box_kind::answers, "a.lua", "say"));
    EXPECT_FALSE(supply::read_box(nlohmann::json::parse(R"({"kind": "words"})"),
                                  ui::box_kind::answers, "a.lua", "say"));
}

TEST(boxes_layout, a_pack_gives_its_boxes_and_a_pack_without_the_file_none) {
    {
        vfs::vfs files;
        files.mount("pack", std::make_unique<vfs::memory_source>());
        const auto content = pack::read_pack_content(files);
        ASSERT_TRUE(content) << content.error().message;
        EXPECT_EQ((*content)->boxes(), nullptr);
    }
    {
        vfs::vfs files;
        auto source = std::make_unique<vfs::memory_source>();
        source->add("layouts/boxes.json", R"({"words": {"x": 4}})");
        files.mount("pack", std::move(source));
        const auto content = pack::read_pack_content(files);
        ASSERT_TRUE(content) << content.error().message;
        ASSERT_NE((*content)->boxes(), nullptr);
        EXPECT_EQ((*content)->boxes()->find("words")->x, 4);
    }
    {
        vfs::vfs files;
        auto source = std::make_unique<vfs::memory_source>();
        source->add("layouts/boxes.json", R"({"words": {"x": "4"}})");
        files.mount("pack", std::move(source));
        const auto content = pack::read_pack_content(files);
        ASSERT_FALSE(content);
        EXPECT_NE(content.error().message.find("layouts/boxes.json"), std::string::npos);
    }
    {
        // A font a box names is one the pack has.
        vfs::vfs files;
        auto source = std::make_unique<vfs::memory_source>();
        source->add("layouts/boxes.json", R"({"corner": {"kind": "words", "font": "big"}})");
        files.mount("pack", std::move(source));
        const auto content = pack::read_pack_content(files);
        ASSERT_FALSE(content);
        EXPECT_NE(content.error().message.find("'corner': there is no font 'big' (fonts/big.json)"),
                  std::string::npos)
            << content.error().message;
    }
    {
        vfs::vfs files;
        auto source = std::make_unique<vfs::memory_source>();
        source->add("layouts/boxes.json", R"({"corner": {"kind": "words", "font": "big"}})");
        source->add("fonts/big.json", "[]");
        files.mount("pack", std::move(source));
        const auto content = pack::read_pack_content(files);
        ASSERT_FALSE(content);
        EXPECT_NE(content.error().message.find("the font 'big' cannot be had"), std::string::npos)
            << content.error().message;
    }
}
