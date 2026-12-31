// The controls of a page (games/common/ui/controls.h) and their rules, without a window: the keys,
// the pointer, held directions, greyed controls, lists, text fields and tips.
#include "games/common/ui/control_skin.h"
#include "games/common/ui/controls.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

content::font block_font() {
    content::font font;
    font.first_char = 32;
    font.glyph_count = 95;
    font.height = 8;
    font.fixed_width = 6;
    font.glyphs.assign(95, std::vector<std::uint8_t>(8, 0xF8));
    font.glyphs[0].assign(8, 0);
    return font;
}

/// A page and its controls, driven a tick at a time.
struct bench {
    input::bindings bindings = ui::default_bindings();
    input::input_state in{bindings};
    render::indexed_renderer r;
    content::font font = block_font();
    ui::control_skin skin;
    ui::control_set set;
    std::function<ui::control_page()> describe;
    std::vector<ui::control_event> events; ///< of the last tick

    explicit bench(std::function<ui::control_page()> page) : describe(std::move(page)) {
        lay_out();
        // (The pointer is first seen in a corner: that is no move.)
        in.handle({input::input_event::kind::pointer, {}, false, 319, 199});
        in.end_tick();
    }
    void lay_out() {
        EXPECT_TRUE(set.set(describe(), r, font, skin, {0, 0, 320, 200})) << set.error();
    }
    void tick() {
        events = set.handle(in);
        in.end_tick();
        lay_out();
    }
    void down(const char* code) { in.handle({input::input_event::kind::button, code, true, 0, 0}); }
    void up(const char* code) { in.handle({input::input_event::kind::button, code, false, 0, 0}); }
    void press(const char* code) {
        down(code);
        tick();
        const auto kept = events;
        up(code);
        tick();
        events = kept;
    }
    void point(int x, int y) {
        in.handle({input::input_event::kind::pointer, {}, false, x, y});
        tick();
    }
    void point_at(const std::string& id) {
        const auto* c = set.find(id);
        ASSERT_NE(c, nullptr) << id;
        point(c->area.x + c->area.w / 2, c->area.y + c->area.h / 2);
    }
    /// A click: a button acts as it is let go, the rest as it goes down.
    void click() {
        down("mouse:left");
        tick();
        auto kept = events;
        up("mouse:left");
        tick();
        events.insert(events.begin(), kept.begin(), kept.end());
    }
    const std::string& focus() const { return set.focus(); }
};

ui::control_page column_of(int buttons, int greyed = -1) {
    ui::control_page page;
    for (int i = 0; i < buttons; ++i)
        page.button("B" + std::to_string(i), {.enabled = i != greyed, .why = "not now"});
    return page;
}

} // namespace

TEST(page_controls, a_column_goes_round_and_greyed_controls_are_passed_over) {
    bench b([] { return column_of(4, 2); });
    EXPECT_EQ(b.focus(), "B0");
    b.press("key:down");
    EXPECT_EQ(b.focus(), "B1");
    b.press("key:down");
    EXPECT_EQ(b.focus(), "B3");
    b.press("pad:dpad_down");
    EXPECT_EQ(b.focus(), "B0");
    b.press("key:up");
    EXPECT_EQ(b.focus(), "B3");
}

TEST(page_controls, a_held_direction_repeats_after_a_wait_and_stops_at_the_end) {
    bench b([] { return column_of(5); });
    b.down("key:down");
    b.tick();
    EXPECT_EQ(b.focus(), "B1");
    for (int i = 1; i < ui::repeat_after; ++i)
        b.tick();
    EXPECT_EQ(b.focus(), "B1");
    b.tick();
    EXPECT_EQ(b.focus(), "B2");
    for (int i = 0; i < ui::repeat_every; ++i)
        b.tick();
    EXPECT_EQ(b.focus(), "B3");
    for (int i = 0; i < 10 * ui::repeat_every; ++i)
        b.tick();
    EXPECT_EQ(b.focus(), "B4");
}

TEST(page_controls, a_row_goes_round_left_and_right_and_a_grid_does_not) {
    bench b([] {
        ui::control_page page;
        page.row();
        page.button("A");
        page.button("B");
        page.end();
        page.grid(2);
        for (const char* n : {"1", "2", "3", "4"})
            page.button(n);
        page.end();
        return page;
    });
    EXPECT_EQ(b.focus(), "A");
    b.press("key:left");
    EXPECT_EQ(b.focus(), "B");
    b.press("key:right");
    EXPECT_EQ(b.focus(), "A");
    b.press("key:down");
    EXPECT_EQ(b.focus(), "1");
    b.press("key:right");
    EXPECT_EQ(b.focus(), "2");
    b.press("key:right");
    EXPECT_EQ(b.focus(), "2");
    b.press("key:down");
    EXPECT_EQ(b.focus(), "4");
    b.press("key:down");
    EXPECT_EQ(b.focus(), "4");
}

TEST(page_controls, left_and_right_change_a_slider_and_a_choice_and_up_and_down_leave) {
    int sail = 90, course = 2;
    bool lamps = false;
    bench b([&] {
        ui::control_page page;
        page.slider("Sail", sail, 0, 100, 10);
        page.choice("Course", {"a", "b", "c"}, course);
        page.toggle("Lamps", lamps);
        return page;
    });
    const auto apply = [&] {
        for (const auto& e : b.events)
            (e.id == "Sail" ? sail : course) = e.value;
        b.lay_out();
    };
    b.press("key:right"), apply();
    EXPECT_EQ(sail, 100);
    b.press("key:right");
    EXPECT_TRUE(b.events.empty()); // (at its end)
    b.press("key:down");
    EXPECT_EQ(b.focus(), "Course");
    b.press("key:right"), apply();
    EXPECT_EQ(course, 0); // (a choice goes round)
    b.press("pad:dpad_left"), apply();
    EXPECT_EQ(course, 2);
    b.press("key:down");
    b.press("pad:south");
    ASSERT_EQ(b.events.size(), 1u);
    EXPECT_EQ(b.events[0], (ui::control_event{ui::control_event::kind::changed, "Lamps", 1, ""}));
}

TEST(page_controls, the_pointer_takes_the_focus_only_as_it_moves_and_a_click_acts) {
    bench b([] { return column_of(4, 2); });
    b.point_at("B1");
    EXPECT_EQ(b.focus(), "B1");
    b.press("key:down");
    EXPECT_EQ(b.focus(), "B3");
    b.tick(); // (the pointer rests over B1)
    EXPECT_EQ(b.focus(), "B3");
    b.point_at("B0");
    b.click();
    ASSERT_EQ(b.events.size(), 1u);
    EXPECT_EQ(b.events[0].id, "B0");
    // A greyed control takes neither the focus nor a click, and says why.
    b.point_at("B2");
    EXPECT_EQ(b.focus(), "B0");
    EXPECT_EQ(b.set.tip_of(), "B2");
    b.click();
    EXPECT_TRUE(b.events.empty());
    // A click on nothing does nothing.
    b.point(310, 190);
    b.click();
    EXPECT_TRUE(b.events.empty());
}

TEST(page_controls, a_slider_follows_the_held_pointer) {
    int v = 0;
    bench b([&] {
        ui::control_page page;
        page.slider("S", v, 0, 100, 1);
        return page;
    });
    const auto a = b.set.find("S")->area;
    const int y = a.y + a.h / 2;
    b.point(a.x + a.w / 2, y);
    b.down("mouse:left");
    b.tick();
    for (const auto& e : b.events)
        v = e.value;
    EXPECT_EQ(v, 0);
    b.point(a.x + a.w, y);
    ASSERT_EQ(b.events.size(), 1u);
    EXPECT_EQ(b.events[0].value, 100);
    v = 100;
    b.up("mouse:left");
    b.tick();
    b.point(a.x + a.w / 2, y);
    EXPECT_TRUE(b.events.empty());
}

TEST(page_controls, the_focus_keeps_its_name_when_lines_above_it_go) {
    bool gone = false;
    bench b([&] {
        ui::control_page page;
        if (!gone)
            page.button("First");
        page.button("Sound: On", {.id = "sound"});
        page.button("Last");
        return page;
    });
    b.press("key:down");
    EXPECT_EQ(b.focus(), "sound");
    gone = true;
    b.tick();
    EXPECT_EQ(b.focus(), "sound");
}

TEST(page_controls, two_of_a_name_and_a_slider_with_no_range_are_refused) {
    render::indexed_renderer r;
    const auto font = block_font();
    ui::control_set set;
    ui::control_page twice;
    twice.button("Go");
    twice.button("Go");
    EXPECT_FALSE(set.set(std::move(twice), r, font, {}, {0, 0, 320, 200}));
    EXPECT_NE(set.error().find("'Go'"), std::string::npos) << set.error();
    ui::control_page flat;
    flat.slider("S", 1, 1, 1, 1);
    EXPECT_FALSE(set.set(std::move(flat), r, font, {}, {0, 0, 320, 200}));
    // (The same name in two groups is two names.)
    ui::control_page groups;
    groups.panel("One");
    groups.button("Go");
    groups.end();
    groups.panel("Two");
    groups.button("Go");
    groups.end();
    EXPECT_TRUE(set.set(std::move(groups), r, font, {}, {0, 0, 320, 200})) << set.error();
    EXPECT_NE(set.find("Two/Go"), nullptr);
}

namespace {

ui::control_page list_of(int lines, bool more) {
    ui::control_page page;
    if (more)
        page.button("Above");
    page.scroll("list", 3);
    for (int i = 0; i < lines; ++i)
        page.line("L" + std::to_string(i), {"L"}, {1});
    page.end();
    if (more)
        page.button("Below");
    return page;
}

} // namespace

TEST(page_controls, a_list_alone_goes_round_and_scrolls_with_the_focus) {
    bench b([] { return list_of(8, false); });
    b.press("key:up");
    EXPECT_EQ(b.focus(), "list/L7");
    EXPECT_EQ(b.set.scrolled("list"), 5);
    b.press("key:down");
    EXPECT_EQ(b.focus(), "list/L0");
    EXPECT_EQ(b.set.scrolled("list"), 0);
    b.press("key:pagedown");
    EXPECT_EQ(b.focus(), "list/L3");
    b.press("pad:south");
    ASSERT_EQ(b.events.size(), 1u);
    EXPECT_EQ(b.events[0].id, "list/L3");
}

TEST(page_controls, a_list_among_other_controls_is_gone_through_and_left) {
    bench b([] { return list_of(5, true); });
    // (Come round to from above again, the list is entered at the first line it shows.)
    for (const char* expected :
         {"list/L0", "list/L1", "list/L2", "list/L3", "list/L4", "Below", "Above", "list/L2"}) {
        b.press("key:down");
        EXPECT_EQ(b.focus(), expected);
    }
}

TEST(page_controls, the_wheel_scrolls_the_list_and_leaves_the_focus) {
    bench b([] { return list_of(9, false); });
    b.point(20, 10);
    const auto focus = b.focus();
    b.press("mouse:wheel_down");
    EXPECT_EQ(b.set.scrolled("list"), 3);
    EXPECT_EQ(b.focus(), focus);
}

TEST(page_controls, a_text_field_types_and_escape_ends_the_typing_before_it_leaves) {
    std::string text = "Ab";
    bench b([&] {
        ui::control_page page;
        page.text_field("Name", text, 5);
        page.button("Other");
        return page;
    });
    const auto apply = [&] {
        for (const auto& e : b.events)
            if (e.what == ui::control_event::kind::changed)
                text = e.text;
        b.lay_out();
    };
    b.press("pad:south");
    EXPECT_TRUE(b.set.typing());
    b.press("key:backspace"), apply();
    b.press("key:c"), apply();
    b.press("key:space"), apply();
    b.down("key:left_shift");
    b.press("key:d"), apply();
    b.up("key:left_shift");
    b.press("key:1"), apply();
    b.press("key:2"), apply(); // (full)
    EXPECT_EQ(text, "Ac D1");
    b.press("key:down");
    EXPECT_EQ(b.focus(), "Name");
    b.press("key:escape");
    EXPECT_FALSE(b.set.typing());
    EXPECT_TRUE(b.events.empty());
    b.press("key:escape");
    ASSERT_EQ(b.events.size(), 1u);
    EXPECT_EQ(b.events[0].what, ui::control_event::kind::back);
}

TEST(page_controls, tabs_are_changed_by_left_right_and_by_a_click_on_a_title) {
    int tab = 0;
    bench b([&] {
        ui::control_page page;
        page.tabs("T", {"a", "b", "c"}, tab);
        return page;
    });
    b.press("key:right");
    ASSERT_EQ(b.events.size(), 1u);
    EXPECT_EQ(b.events[0].value, 1);
    const auto a = b.set.find("T")->area;
    b.point(a.x + a.w - 5, a.y + 2);
    b.click();
    ASSERT_EQ(b.events.size(), 1u);
    EXPECT_EQ(b.events[0].value, 2);
}

TEST(page_controls, the_focus_is_marked_by_a_shape_and_a_tip_comes_up_after_a_while) {
    bench b([] {
        ui::control_page page;
        page.button("A", {.tip = "what A does"});
        page.button("B");
        return page;
    });
    b.skin.looks["default"][1].mark = 9;
    const auto pixel_at = [&](const std::string& id) {
        b.r.clear(0, 0);
        b.set.draw(b.r, b.font, b.skin);
        const auto a = b.set.find(id)->area;
        return b.r.get_pixel(0, a.x + 3, a.y + a.h / 2);
    };
    EXPECT_EQ(pixel_at("A"), 9);
    EXPECT_NE(pixel_at("B"), 9);
    EXPECT_EQ(b.set.tip_of(), "");
    for (int i = 0; i < ui::tip_after; ++i)
        b.tick();
    EXPECT_EQ(b.set.tip_of(), "A");
}

TEST(page_controls, a_button_acts_as_the_pointer_is_let_go_and_sliding_off_takes_it_back) {
    bench b([] { return column_of(3); });
    b.point_at("B1");
    b.down("mouse:left");
    b.tick();
    EXPECT_TRUE(b.events.empty());
    b.point_at("B2"); // (slid onto another: neither acts)
    b.up("mouse:left");
    b.tick();
    EXPECT_TRUE(b.events.empty());
    b.point_at("B1");
    b.down("mouse:left");
    b.tick();
    b.point_at("B2");
    b.point_at("B1"); // (and back)
    b.up("mouse:left");
    b.tick();
    ASSERT_EQ(b.events.size(), 1u);
    EXPECT_EQ(b.events[0].id, "B1");
    // The keys and the pad act as they go down.
    b.down("key:return");
    b.tick();
    EXPECT_EQ(b.events.size(), 1u);
}

TEST(page_controls, the_scroll_thumb_is_dragged_to_both_ends) {
    bench b([] { return list_of(20, false); });
    const auto* const line = b.set.find("list/L0");
    ASSERT_NE(line, nullptr);
    const int x = 315;
    b.point(x, 0);
    int y = -1; // (the first place down the bar whose press neither scrolls nor misses the thumb)
    for (int at = 0; at < 60 && y < 0; ++at) {
        b.point(x, at);
        b.down("mouse:left");
        b.tick();
        if (b.set.scrolled("list") == 0) {
            b.point(x, at + 100);
            if (b.set.scrolled("list") == 17)
                y = at;
        }
        if (y < 0) {
            b.up("mouse:left");
            b.tick();
            while (b.set.scrolled("list") > 0) {
                b.point(20, 10);
                b.press("mouse:wheel_up");
            }
        }
    }
    ASSERT_GE(y, 0);
    EXPECT_TRUE(b.events.empty());
    b.point(x, y);
    EXPECT_EQ(b.set.scrolled("list"), 0);
    b.point(x + 4, y + 6);
    const int part = b.set.scrolled("list");
    EXPECT_GT(part, 0);
    b.up("mouse:left");
    b.tick();
    b.point(x, y + 100);
    EXPECT_EQ(b.set.scrolled("list"), part) << "let go, it stays";
}

TEST(page_controls, a_tip_that_only_repeats_what_is_shown_whole_is_not_put_up) {
    const std::string over(60, 'w'); // (wider than the page: 8 units a letter)
    bench b([&] {
        ui::control_page page;
        page.button("Same", {.tip = "Same"});
        page.button("Other", {.tip = "more about it"});
        page.button(over, {.id = "cut", .tip = over});
        page.line("whole", {"Fire", "Space"}, {1, 2}, {.tip = "Fire: Space"});
        page.line("fewer", {"Fire", "Space +1"}, {1, 2}, {.tip = "Fire: Space, F"});
        page.line("short", {"Fire", over}, {1, 2}, {.tip = "Fire: " + over});
        return page;
    });
    for (const auto& [id, shown] : std::vector<std::pair<std::string, bool>>{
             {"Same", false}, {"Other", true}, {"cut", true}, {"whole", false},
             {"fewer", true}, {"short", true}}) {
        b.point_at(id);
        EXPECT_EQ(b.set.tip_of(), shown ? id : "") << id;
    }
}

TEST(page_controls, a_gutter_is_kept_between_a_lines_cells_and_before_a_value) {
    bench b([] {
        ui::control_page page;
        page.line("l", {"a", "b"}, {1, 2});
        return page;
    });
    const auto* const line = b.set.find("l");
    const auto first = ui::line_cell(*line->node, 0, line->area, 6, 0);
    const auto close = ui::line_cell(*line->node, 1, line->area, 6, 0);
    const auto apart = ui::line_cell(*line->node, 1, line->area, 6, 12);
    EXPECT_EQ(ui::line_cell(*line->node, 0, line->area, 6, 12).x, first.x);
    EXPECT_EQ(apart.x, close.x + 12);
    EXPECT_EQ(apart.x + apart.room, close.x + close.room) << "it ends where it did";
    EXPECT_EQ(ui::value_column(line->area.w, 12), line->area.w / 2 + 12);
}

TEST(page_controls, a_group_is_greyed_with_one_reason_and_the_nearest_is_told) {
    bench b([] {
        ui::control_page page;
        page.button("Free");
        page.panel("P", {.enabled = false, .why = "outer"});
        page.button("A");
        page.row({.enabled = false, .why = "inner"});
        page.button("B");
        page.button("C", {.enabled = false, .why = "own"});
        page.end();
        page.column({.enabled = false});
        page.button("D");
        page.end();
        page.end();
        return page;
    });
    b.press("key:down");
    EXPECT_EQ(b.focus(), "Free");
    for (const auto& [id, why] : std::vector<std::pair<std::string, std::string>>{
             {"P/A", "outer"}, {"P/B", "inner"}, {"P/C", "own"}, {"P/D", "outer"}}) {
        b.point_at(id);
        EXPECT_EQ(b.set.tip_of(), id);
        EXPECT_EQ(b.set.find(id)->why, why);
        b.click();
        EXPECT_TRUE(b.events.empty()) << id;
    }
}

TEST(page_controls, a_panel_called_as_a_control_hides_no_tip) {
    bench b([] {
        ui::control_page page;
        page.panel("Go");
        page.end();
        page.button("Go", {.tip = "what it does"});
        return page;
    });
    for (int i = 0; i < ui::tip_after; ++i)
        b.tick();
    EXPECT_EQ(b.set.tip_of(), "Go");
    EXPECT_EQ(b.set.find("Go")->node->kind, ui::control_kind::button);
}

TEST(page_controls, the_pointer_has_the_control_on_top) {
    bench b([] {
        ui::control_page page;
        page.button("Under", {.at = render::rect{10, 10, 100, 20}});
        page.button("Over", {.at = render::rect{50, 10, 100, 20}});
        return page;
    });
    b.point(70, 20);
    b.click();
    ASSERT_EQ(b.events.size(), 1u);
    EXPECT_EQ(b.events[0].id, "Over");
    b.point(20, 20);
    b.click();
    EXPECT_EQ(b.events.at(0).id, "Under");
}

TEST(page_controls, a_row_shares_its_width_and_its_height_by_the_real_widths) {
    // (The words have 40 units: five lines of them, not the two that half the row would need.)
    bench b([] {
        ui::control_page page;
        page.row();
        page.words("one two three four five", {.width = 40});
        page.button("Wide");
        page.button("Away", {.at = render::rect{200, 150, 50, 20}});
        page.end();
        page.button("Next");
        return page;
    });
    EXPECT_EQ(b.set.find("Wide")->area.w,
              320 - 40 - b.skin.gap); // (the one with a place has no share)
    EXPECT_GE(b.set.find("Next")->area.y, 4 * b.font.height);
}

TEST(page_controls, typing_follows_the_order_of_the_presses_and_backspace_held_goes_on) {
    std::string text;
    bench b([&] {
        ui::control_page page;
        page.text_field("Name", text, 20);
        return page;
    });
    const auto apply = [&] {
        for (const auto& e : b.events)
            if (e.what == ui::control_event::kind::changed)
                text = e.text;
        b.lay_out();
    };
    b.press("key:return");
    for (const char* const code : {"key:t", "key:e", "key:a", "key:_"})
        b.down(code); // (all within a tick)
    b.tick(), apply();
    EXPECT_EQ(text, "tea-");
    b.down("key:backspace");
    for (int i = 0; i <= ui::repeat_after; ++i)
        b.tick(), apply();
    EXPECT_EQ(text, "te");
    for (int i = 0; i < ui::repeat_every; ++i)
        b.tick(), apply();
    EXPECT_EQ(text, "t");
}

TEST(page_controls, a_direction_held_since_before_the_page_does_not_move) {
    input::bindings bindings = ui::default_bindings();
    input::input_state in{bindings};
    in.handle({input::input_event::kind::button, "key:down", true, 0, 0});
    in.end_tick();
    render::indexed_renderer r;
    ui::control_set set;
    const auto font = block_font();
    for (int i = 0; i < 3 * ui::repeat_after; ++i) {
        ASSERT_TRUE(set.set(column_of(3), r, font, {}, {0, 0, 320, 200}));
        static_cast<void>(set.handle(in));
        in.end_tick();
    }
    EXPECT_EQ(set.focus(), "B0");
}

TEST(page_controls, a_chosen_line_is_marked_when_the_focus_is_elsewhere) {
    int chosen = 1;
    bench b([&] {
        ui::control_page page;
        page.button("Above");
        page.scroll("list", 3);
        for (int i = 0; i < 3; ++i)
            page.line("L" + std::to_string(i), {"L"}, {1}, {.chosen = i == chosen});
        page.end();
        return page;
    });
    const auto row_of = [&](const std::string& id) {
        b.r.clear(0, 0);
        b.set.draw(b.r, b.font, b.skin);
        const auto a = b.set.find(id)->area;
        std::vector<int> out;
        for (int x = 0; x < 8; ++x)
            out.push_back(b.r.get_pixel(0, a.x + x, a.y + a.h / 2));
        return out;
    };
    b.skin.looks["line_chosen"][0].mark = 9;
    EXPECT_NE(row_of("list/L1"), row_of("list/L2"));
    EXPECT_EQ(row_of("list/L1")[0], 9);
}

TEST(page_controls, words_too_long_are_cut_with_dots_and_stay_inside) {
    // (Nothing of a title or a label is drawn beyond its control.)
    const std::string words(200, 'W');
    bench b([&] {
        ui::control_page page;
        page.panel(words, {.at = render::rect{20, 20, 100, 60}});
        page.end();
        page.tabs("T", {words, words}, 0, {.at = render::rect{20, 100, 100, 20}});
        page.button(words, {.at = render::rect{20, 140, 100, 20}});
        return page;
    });
    b.r.clear(0, 0);
    b.set.draw(b.r, b.font, b.skin);
    for (int y = 0; y < 200; ++y)
        for (int x = 121; x < 320; ++x)
            ASSERT_EQ(b.r.get_pixel(0, x, y), 0) << x << ", " << y;
}

TEST(page_controls, a_page_of_a_few_dozen_controls_lays_out_quickly) {
    render::indexed_renderer r;
    const auto font = block_font();
    ui::control_set set;
    const auto page = [] {
        ui::control_page p;
        for (int i = 0; i < 16; ++i) {
            p.row();
            p.words("A line of words " + std::to_string(i));
            p.button("Button " + std::to_string(i));
            p.button("Other " + std::to_string(i));
            p.end();
        }
        return p;
    };
    constexpr int times = 1000;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < times; ++i)
        ASSERT_TRUE(set.set(page(), r, font, {}, {0, 0, 640, 360}));
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now() - start)
                        .count();
    std::printf("48 controls described and laid out in %lld microseconds\n",
                static_cast<long long>(us / times));
}

namespace {

/// A switch of its own style in a row of the page, or the skin's.
ui::control_page lamp(bool on, std::optional<ui::toggle_style> style = std::nullopt) {
    ui::control_page page;
    page.toggle("Lamps", on, {.style = style});
    return page;
}

/// The pixels `mark` covers, a row after another.
std::vector<std::uint8_t> drawn(bench& b, const render::rect& mark) {
    b.r.clear(0, 1);
    b.set.draw(b.r, b.font, b.skin);
    std::vector<std::uint8_t> out;
    for (int y = mark.y; y < mark.y + mark.h; ++y)
        for (int x = mark.x; x < mark.x + mark.w; ++x)
            out.push_back(b.r.get_pixel(0, x, y));
    return out;
}

constexpr ui::toggle_style all_styles[] = {ui::toggle_style::check, ui::toggle_style::toggle_switch,
                                           ui::toggle_style::pair};

} // namespace

TEST(page_controls, on_and_off_are_a_check_box_unless_the_skin_or_the_control_says_otherwise) {
    bench plain([] { return lamp(true); });
    EXPECT_EQ(plain.set.find("Lamps")->style, ui::toggle_style::check);
    EXPECT_EQ(plain.set.find("Lamps")->mark.w, plain.set.find("Lamps")->mark.h);
    plain.skin.toggles = ui::toggle_style::pair;
    plain.lay_out();
    EXPECT_EQ(plain.set.find("Lamps")->style, ui::toggle_style::pair);
    bench own([] { return lamp(true, ui::toggle_style::toggle_switch); });
    own.skin.toggles = ui::toggle_style::pair;
    own.lay_out();
    EXPECT_EQ(own.set.find("Lamps")->style, ui::toggle_style::toggle_switch);

    EXPECT_EQ(ui::toggle_style_of("check"), ui::toggle_style::check);
    EXPECT_EQ(ui::toggle_style_of("switch"), ui::toggle_style::toggle_switch);
    EXPECT_EQ(ui::toggle_style_of("pair"), ui::toggle_style::pair);
    EXPECT_FALSE(ui::toggle_style_of("Check"));
}

TEST(page_controls, a_click_on_a_side_of_the_pair_chooses_that_side) {
    for (const bool on : {false, true}) {
        bench b([&] { return lamp(on, ui::toggle_style::pair); });
        const auto mark = b.set.find("Lamps")->mark;
        const auto click_at = [&](int x) {
            b.point(x, mark.y + mark.h / 2);
            b.click();
            return b.events;
        };
        for (const int side : {0, 1}) {
            const int quarter = mark.x + mark.w * (1 + 2 * side) / 4;
            const auto events = click_at(quarter);
            if ((side == 1) == on)
                EXPECT_TRUE(events.empty()) << on << " " << side; // (it holds already)
            else
                EXPECT_EQ(events, (std::vector<ui::control_event>{
                                      {ui::control_event::kind::changed, "Lamps", side, ""}}))
                    << on << " " << side;
        }
        // (On the label it turns over, as do the keys.)
        ASSERT_EQ(click_at(mark.x / 2).size(), 1u);
        EXPECT_EQ(b.events[0].value, on ? 0 : 1);
        b.press("key:return");
        ASSERT_EQ(b.events.size(), 1u);
        EXPECT_EQ(b.events[0].value, on ? 0 : 1);
    }
}

TEST(page_controls, each_style_stays_inside_a_narrow_control_and_on_looks_unlike_off) {
    for (const auto style : all_styles)
        for (const int width : {320, 120, 80}) {
            SCOPED_TRACE(std::to_string(static_cast<int>(style)) + " in " + std::to_string(width));
            bool on = false;
            bench b([&] {
                ui::control_page page;
                page.toggle("Lamps", on, {.style = style, .at = render::rect{4, 4, width, 24}});
                return page;
            });
            b.font.height = 16;
            b.font.glyphs.assign(95, std::vector<std::uint8_t>(16, 0xF8));
            b.font.glyphs[0].assign(16, 0);
            b.skin = ui::themed_skin(ui::default_theme());
            b.skin.row = 24;
            b.lay_out();
            const auto mark = b.set.find("Lamps")->mark;
            EXPECT_GE(mark.x, 4);
            EXPECT_LE(mark.x + mark.w, 4 + width);
            EXPECT_GE(mark.y, 4);
            EXPECT_LE(mark.y + mark.h, 28);
            const auto off = drawn(b, mark);
            on = true;
            b.lay_out();
            EXPECT_NE(drawn(b, mark), off);
        }
}

TEST(page_controls, each_style_shows_on_and_off_in_the_lowest_row_there_is) {
    // (A skin's `row` is 8 or more, whatever the font.)
    for (const auto style : all_styles)
        for (const int row : {8, 9, 12, 13, 14, 18, 24}) {
            SCOPED_TRACE(std::to_string(static_cast<int>(style)) + " in a row of " +
                         std::to_string(row));
            bool on = false;
            bench b([&] { return lamp(on, style); });
            b.font.height = 16;
            // (Letters that draw nothing: the shape alone is to say it.)
            b.font.glyphs.assign(95, std::vector<std::uint8_t>(16, 0));
            b.skin = ui::themed_skin(ui::default_theme());
            b.skin.row = row;
            b.lay_out();
            const auto mark = b.set.find("Lamps")->mark;
            const auto off = drawn(b, mark);
            on = true;
            b.lay_out();
            EXPECT_NE(drawn(b, mark), off);
        }
}

TEST(page_controls, a_very_narrow_pair_moves_to_the_edge_and_not_into_what_is_beside_it) {
    bench b([] {
        ui::control_page page;
        page.toggle("Lamps", true,
                    {.style = ui::toggle_style::pair, .at = render::rect{4, 4, 60, 24}});
        return page;
    });
    b.skin.pad = 10;
    b.lay_out();
    const auto mark = b.set.find("Lamps")->mark;
    EXPECT_GE(mark.x, 4);
    EXPECT_LE(mark.x + mark.w, 4 + 60);
}

TEST(page_controls, the_words_of_a_pair_can_be_read_where_the_switchs_track_is_not_drawn) {
    bench b([] { return lamp(true, ui::toggle_style::pair); });
    b.font.height = 16;
    b.font.glyphs.assign(95, std::vector<std::uint8_t>(16, 0xF8));
    auto theme = ui::default_theme();
    theme["switch_off"] = -1;
    b.skin = ui::themed_skin(theme);
    b.lay_out();
    const auto seen = drawn(b, b.set.find("Lamps")->mark);
    EXPECT_EQ(std::ranges::count(seen, 0), 0);
    EXPECT_GT(std::ranges::count(seen, theme.at("row_focus")), 0);
}

// ---- lines and buttons a page draws itself

TEST(page_controls, words_and_values_have_colours_of_their_own_but_where_greyed) {
    const auto page = [](bool enabled) {
        ui::control_page p;
        p.button("Top");
        p.words("Aa", {.colour = 71});
        p.button("Bb", {.enabled = enabled, .colour = 72});
        p.slider("Cc", 5, 0, 9, 1, {.enabled = enabled, .colour = 73, .value_colour = 74});
        p.choice("Dd", {"x", "y"}, 0, {.enabled = enabled, .value_colour = 75});
        p.text_field("Ee", "zz", 9, {.enabled = enabled, .colour = 76, .value_colour = 77});
        p.toggle("Ff", true, {.enabled = enabled, .colour = 78, .value_colour = 79});
        p.line("l", {"Gg", "Hh"}, {1, 1},
               {.enabled = enabled, .colour = 80, .part_colours = {-1, 81}});
        p.tabs("t", {"Ii", "Jj"}, 0, {.colour = 82, .part_colours = {83, -1}});
        return p;
    };
    // The colours of the picture, with the focus on `focus`.
    const auto colours = [&](bool enabled, const char* focus) {
        bench b([&] { return page(enabled); });
        b.skin = ui::themed_skin(ui::default_theme());
        b.skin.looks["slider"][1].text = 99; // (a look that writes the focus in its own colour)
        b.lay_out();
        b.set.focus_on(focus);
        b.r.clear(0, 0);
        b.set.draw(b.r, b.font, b.skin);
        const auto& drawn = b.r.screen_image();
        return std::set<int>(drawn.pixels.begin(), drawn.pixels.end());
    };
    const auto usual = colours(true, "Top");
    for (int c = 71; c <= 83; ++c)
        EXPECT_TRUE(usual.contains(c)) << c;
    const auto greyed = colours(false, "Top");
    for (int c = 72; c <= 81; ++c)
        EXPECT_FALSE(greyed.contains(c)) << c;
    const auto focused = colours(true, "Cc");
    EXPECT_TRUE(focused.contains(99));
    EXPECT_FALSE(focused.contains(73) || focused.contains(74)) << "the look's own for the focus";
}

TEST(page_controls, a_page_draws_the_inside_of_its_own_lines_and_is_told_which_has_the_focus) {
    std::vector<std::string> drawn;
    bench b([&] {
        ui::control_page page;
        page.scroll("list", 3, {.at = render::rect{10, 10, 200, 62}});
        for (const char* name : {"A", "B"}) {
            ui::control_options o;
            o.paint = [&drawn, name](const ui::control_paint& on) {
                drawn.push_back(std::string(name) + (on.focused ? "+" : "") +
                                (on.area.w > 0 ? "" : "?"));
            };
            page.line(name, {}, {}, std::move(o));
        }
        page.end();
        return page;
    });
    b.press("key:down");
    drawn.clear();
    b.set.draw(b.r, b.font, b.skin);
    EXPECT_EQ(drawn, (std::vector<std::string>{"A", "B+"}));
}

TEST(page_controls, a_line_with_steps_tells_left_and_right_and_clicks_on_its_arrows) {
    using kind = ui::control_event::kind;
    bench b([] {
        ui::control_page page;
        page.scroll("list", 3, {.at = render::rect{10, 10, 200, 62}});
        page.line("A", {}, {}, {.steps = 40});
        page.line("B", {}, {}, {.steps = 40});
        page.end();
        return page;
    });
    const auto told = [&](kind what, int value) {
        return b.events.size() == 1 && b.events[0].what == what && b.events[0].id == "list/B" &&
               (what != kind::changed || b.events[0].value == value);
    };
    b.press("key:down");
    b.press("key:left");
    EXPECT_TRUE(told(kind::changed, -1));
    b.press("key:right");
    EXPECT_TRUE(told(kind::changed, 1));
    EXPECT_EQ(b.focus(), "list/B");
    b.press("key:return");
    EXPECT_TRUE(told(kind::chosen, 0));
    const auto a = b.set.find("list/B")->area;
    b.point(a.x + a.w - 35, a.y + 4);
    b.click();
    EXPECT_TRUE(told(kind::changed, -1));
    b.point(a.x + a.w - 5, a.y + 4);
    b.click();
    EXPECT_TRUE(told(kind::changed, 1));
    b.point(a.x + 5, a.y + 4);
    b.click();
    EXPECT_TRUE(told(kind::chosen, 0));
}

TEST(page_controls, a_scrolling_area_can_have_lower_lines_and_keep_the_words_over_a_line) {
    bench b([] {
        ui::control_page page;
        ui::control_options list;
        list.at = render::rect{10, 10, 200, 33};
        list.line_height = 11;
        list.headings = true;
        page.scroll("list", 3, std::move(list));
        page.words("First");
        for (const char* name : {"A", "B", "C"})
            page.line(name, {}, {});
        page.words("Second");
        for (const char* name : {"D", "E", "F"})
            page.line(name, {}, {});
        page.end();
        return page;
    });
    EXPECT_EQ(b.set.find("list/A")->area.y, 21);
    EXPECT_EQ(b.set.find("list/B")->area.y, 32);
    for (int i = 0; i < 5; ++i)
        b.press("key:down");
    EXPECT_EQ(b.focus(), "list/F");
    b.press("key:up");
    b.press("key:up"); // (to D, whose words over it come into view with it)
    EXPECT_EQ(b.focus(), "list/D");
    EXPECT_EQ(b.set.scrolled("list"), 4);
    for (int i = 0; i < 3; ++i)
        b.press("key:up");
    EXPECT_EQ(b.focus(), "list/A");
    EXPECT_EQ(b.set.scrolled("list"), 0);
}

TEST(page_controls, a_list_the_wheel_has_moved_stays_where_it_is_under_the_pointer) {
    bench b([] {
        ui::control_page page;
        ui::control_options list;
        list.at = render::rect{10, 10, 200, 56};
        list.headings = true;
        page.scroll("list", 2, std::move(list));
        page.words("First");
        for (const char* name : {"A", "B", "C"})
            page.line(name, {}, {});
        page.words("Second");
        for (const char* name : {"D", "E"})
            page.line(name, {}, {});
        page.end();
        return page;
    });
    // (To the end: D is the first line shown, and the words over it are just out of sight.)
    b.point(50, 30);
    b.press("mouse:wheel_down");
    b.press("mouse:wheel_down");
    const int first = b.set.scrolled("list");
    ASSERT_EQ(first, 5);
    const std::string top = "list/D";
    ASSERT_TRUE(b.set.find(top)->shown);
    b.point_at(top);
    EXPECT_EQ(b.focus(), top);
    EXPECT_EQ(b.set.scrolled("list"), first) << "the line moved from under the pointer";
    b.click();
    ASSERT_FALSE(b.events.empty()) << "the click was lost";
    EXPECT_EQ(b.events.front().id, top);
}
