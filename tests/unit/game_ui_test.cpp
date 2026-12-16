#include "games/common/session.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <sstream>

using namespace starspeed;
using namespace starspeed::games::ui;

namespace {

/// A fixed-width test font: 'A'..'Z' and space-free glyphs, every cell 5 pixels wide.
content::font make_font() {
    content::font f;
    f.first_char = 'A';
    f.glyph_count = 26;
    f.height = 3;
    f.spacing = 1;
    f.fixed_width = 4; // advance 5
    f.row_bytes = 1;
    for (int c = 0; c < 26; ++c)
        f.glyphs.push_back(std::vector<std::uint8_t>(3, 0xF0));
    return f;
}

input::input_state press(const input::bindings& b, std::initializer_list<const char*> codes) {
    input::input_state in(b);
    for (const char* c : codes)
        in.handle({input::input_event::kind::button, c, true, 0, 0});
    return in;
}

input::bindings ui_bindings() {
    input::bindings b;
    b.set("ui.up", {"key:up"});
    b.set("ui.down", {"key:down"});
    b.set("ui.select", {"key:return"});
    b.set("ui.back", {"key:escape"});
    return b;
}

} // namespace

TEST(wrap_text, breaks_at_spaces_and_respects_newlines) {
    render::indexed_renderer r;
    const auto font = make_font();
    // Each letter is 5 pixels, a space 0 (not in the font): "AB CD" is 20 wide as a line.
    EXPECT_EQ(wrap_text(r, font, "AB CD EF", 100), (std::vector<std::string>{"AB CD EF"}));
    EXPECT_EQ(wrap_text(r, font, "AB CD EF", 20), (std::vector<std::string>{"AB CD", "EF"}));
    EXPECT_EQ(wrap_text(r, font, "AB\nCD", 100), (std::vector<std::string>{"AB", "CD"}));
    EXPECT_EQ(wrap_text(r, font, "", 100), (std::vector<std::string>{""}));
    EXPECT_EQ(wrap_text(r, font, "   AB   CD ", 100), (std::vector<std::string>{"AB CD"}));
}

TEST(wrap_text, splits_words_wider_than_the_line) {
    render::indexed_renderer r;
    const auto font = make_font();
    // 10 letters = 50 px in a 20 px line: pieces of four letters.
    EXPECT_EQ(wrap_text(r, font, "ABCDEFGHIJ", 20),
              (std::vector<std::string>{"ABCD", "EFGH", "IJ"}));
}

TEST(menu, moves_selects_and_goes_back) {
    const auto b = ui_bindings();
    menu m;
    m.set_items({{"ONE", true}, {"TWO", true}, {"THREE", true}});
    EXPECT_EQ(m.selected(), 0);
    EXPECT_EQ(m.handle(press(b, {"key:down"})), menu::result::none);
    EXPECT_EQ(m.selected(), 1);
    EXPECT_EQ(m.handle(press(b, {"key:down"})), menu::result::none);
    EXPECT_EQ(m.handle(press(b, {"key:down"})), menu::result::none);
    EXPECT_EQ(m.selected(), 0); // wraps around
    EXPECT_EQ(m.handle(press(b, {"key:up"})), menu::result::none);
    EXPECT_EQ(m.selected(), 2);
    EXPECT_EQ(m.handle(press(b, {"key:return"})), menu::result::chosen);
    EXPECT_EQ(m.handle(press(b, {"key:escape"})), menu::result::back);
    EXPECT_EQ(m.handle(press(b, {})), menu::result::none);
}

TEST(menu, skips_disabled_items) {
    const auto b = ui_bindings();
    menu m;
    m.set_items({{"OFF", false}, {"ON", true}, {"OFF TOO", false}, {"LAST", true}});
    EXPECT_EQ(m.selected(), 1); // starts on the first enabled item
    m.handle(press(b, {"key:down"}));
    EXPECT_EQ(m.selected(), 3);
    m.handle(press(b, {"key:down"}));
    EXPECT_EQ(m.selected(), 1);
    m.select(2); // cannot select a disabled item
    EXPECT_EQ(m.selected(), 1);
    menu empty;
    EXPECT_EQ(empty.handle(press(b, {"key:return"})), menu::result::none);
    menu all_off;
    all_off.set_items({{"A", false}});
    EXPECT_EQ(all_off.handle(press(b, {"key:return"})), menu::result::none);
}

TEST(menu, draws_a_highlight_behind_the_selected_item) {
    render::indexed_renderer r;
    install_ui_palette(r);
    const auto font = make_font();
    theme t;
    menu m;
    m.set_items({{"AB", true}, {"CD", true}});
    m.draw(r, {}, font, t, 10, 20, 50, 9);
    EXPECT_EQ(r.get_pixel(0, 9, 19), t.highlight); // the bar behind the first item
    EXPECT_EQ(r.get_pixel(0, 9, 28), 0);           // not behind the second
    EXPECT_EQ(r.get_pixel(0, 10, 20), t.highlight_text);
    EXPECT_EQ(r.get_pixel(0, 10, 29), t.text);
}

TEST(ui_palette, installs_the_theme_colours) {
    render::indexed_renderer r;
    install_ui_palette(r);
    EXPECT_NE(r.palette().colors[250], (content::rgb{0, 0, 0}));
    EXPECT_NE(r.palette().colors[252], r.palette().colors[250]);
}

namespace {

struct counting_screen final : screen {
    std::string_view name() const override { return "counting"; }
    explicit counting_screen(int id, screen_action next = screen_action::none())
        : id(id), reply(std::move(next)) {}
    screen_action update(screen_context&) override {
        ++updates;
        return std::move(reply);
    }
    void draw(screen_context&) override { ++draws; }
    int id, updates = 0, draws = 0;
    screen_action reply;
};

} // namespace

TEST(screen_stack, applies_push_pop_replace_and_quit) {
    render::indexed_renderer r;
    const auto font = make_font();
    const theme t;
    const auto b = ui_bindings();
    input::input_state in(b);
    screen_context ctx{r, in, font, t};

    screen_stack stack;
    EXPECT_FALSE(stack.update(ctx)); // nothing to run
    auto first = std::make_unique<counting_screen>(
        1, screen_action::push(std::make_unique<counting_screen>(2, screen_action::pop())));
    auto* first_ptr = first.get();
    stack.push(std::move(first));

    EXPECT_TRUE(stack.update(ctx)); // screen 1 pushes screen 2
    EXPECT_EQ(stack.size(), 2u);
    stack.draw(ctx); // only the top is drawn
    EXPECT_EQ(first_ptr->draws, 0);
    EXPECT_TRUE(stack.update(ctx)); // screen 2 pops itself
    EXPECT_EQ(stack.size(), 1u);
    EXPECT_EQ(stack.top(), first_ptr);
    stack.draw(ctx);
    EXPECT_EQ(first_ptr->draws, 1);

    screen_stack s2;
    s2.push(std::make_unique<counting_screen>(
        1, screen_action::replace(std::make_unique<counting_screen>(2))));
    EXPECT_TRUE(s2.update(ctx));
    EXPECT_EQ(s2.size(), 1u);
    EXPECT_EQ(static_cast<counting_screen*>(s2.top())->id, 2);

    screen_stack s3;
    s3.push(std::make_unique<counting_screen>(1, screen_action::quit()));
    EXPECT_FALSE(s3.update(ctx));
    EXPECT_TRUE(s3.empty());

    screen_stack s4;
    s4.push(std::make_unique<counting_screen>(1, screen_action::pop()));
    EXPECT_FALSE(s4.update(ctx)); // popping the last screen ends the game
}

TEST(controls, the_default_actions_do_not_clash_and_all_have_a_name_and_a_meaning) {
    EXPECT_TRUE(binding_conflicts(default_bindings()).empty());
    for (const auto& e : binding_table()) {
        // (The thrusters and the window key have a key only in a game that gives one.)
        if (e.action != "flight.window_next" && !e.action.starts_with("flight.sway_") &&
            !e.action.starts_with("flight.heave_") && !e.action.starts_with("flight.roll_") &&
            !e.action.starts_with("flight.surge_")) {
            EXPECT_FALSE(e.codes.empty()) << e.action;
        }
        EXPECT_FALSE(e.what.empty()) << e.action;
        EXPECT_EQ(default_bindings().codes(e.action), e.codes) << e.action;
    }
}

TEST(controls, two_fight_actions_on_one_key_are_a_clash_but_a_menu_and_a_fight_are_not) {
    auto b = default_bindings();
    b.set("flight.kamikaze", {"key:f"}); // the fighter's key
    const auto clashes = binding_conflicts(b);
    ASSERT_EQ(clashes.size(), 1u);
    EXPECT_NE(clashes[0].find("key:f"), std::string::npos);
    // (Space is the menus' choice and the fight's view change.)
    auto c = default_bindings();
    c.set("flight.view_next", {"key:return"}); // the menus' too, and the fire key's
    EXPECT_EQ(binding_conflicts(c).size(), 1u) << "only the fire key shares it with a fight action";
}

TEST(controls, a_key_that_opens_a_page_may_be_one_the_program_takes_only_with_alt) {
    starspeed::games::ui::action_registry actions;
    ASSERT_TRUE(actions.add("m", {"mod.m.log", {"key:l"}, "m: log", 5, true}));
    EXPECT_TRUE(binding_conflicts(actions.defaults(), actions.table()).empty())
        << "Alt-L still loads";
    EXPECT_TRUE(actions_sharing(actions.defaults(), "mod.m.log", actions.table()).empty());
    // A key the program takes by itself is a clash, over a fight and over the chart.
    auto b = actions.defaults();
    b.set("mod.m.log", {"key:m"});
    EXPECT_EQ(binding_conflicts(b, actions.table()).size(), 2u);
    // Only an action that opens a page may be said to be used in both.
    EXPECT_FALSE(actions.add("m", {"mod.m.other", {"key:o"}, "m: other", 5}));
    EXPECT_FALSE(actions.add("m", {"mod.m.third", {"key:o"}, "m: third", 1, true}));
}

TEST(controls, the_keys_page_offers_the_ctrl_only_where_a_key_is_shared) {
    const auto has = [](const std::vector<std::string>& v, const char* a) {
        return std::find(v.begin(), v.end(), a) != v.end();
    };
    const auto table = binding_table();
    keys_offer all;
    all.windows = all.hold = all.thrust = all.thrusters = true;
    // The original games' keys share none: the Ctrl does nothing.
    auto plain = default_bindings();
    EXPECT_FALSE(has(keys_page_actions(table, plain, "flight.", all), "flight.ctrl"));
    // A game that puts the jettison on the spindrive's key tells them apart with it.
    auto shared = default_bindings();
    shared.set("flight.jettison", shared.codes("flight.spindrive"));
    EXPECT_TRUE(has(keys_page_actions(table, shared, "flight.", all), "flight.ctrl"));
}

TEST(controls, the_keys_page_offers_the_hail_only_where_fleets_are_met_on_a_journey) {
    const auto has = [](const std::vector<std::string>& v, const char* a) {
        return std::find(v.begin(), v.end(), a) != v.end();
    };
    const auto table = binding_table();
    const auto b = default_bindings();
    EXPECT_EQ(b.codes("flight.hail"), (std::vector<std::string>{"key:o", "pad:right_shoulder"}));
    EXPECT_TRUE(binding_conflicts(b, table).empty()) << "the hail's key is its own";
    keys_offer none;
    EXPECT_FALSE(has(keys_page_actions(table, b, "flight.", none), "flight.hail"));
    keys_offer meetings;
    meetings.meetings = true;
    EXPECT_TRUE(has(keys_page_actions(table, b, "flight.", meetings), "flight.hail"));
    EXPECT_EQ(binding_label("flight.hail"), "Hail");
}

TEST(controls, the_keys_page_offers_the_cinematic_key_only_where_the_game_has_cinematic_views) {
    const auto has = [](const std::vector<std::string>& v, const char* a) {
        return std::find(v.begin(), v.end(), a) != v.end();
    };
    const auto table = binding_table();
    const auto b = default_bindings();
    EXPECT_EQ(b.codes("flight.cinematic_next"), (std::vector<std::string>{"key:f2", "pad:back"}));
    EXPECT_TRUE(binding_conflicts(b, table).empty()) << "the key and the button are its own";
    keys_offer none;
    EXPECT_FALSE(has(keys_page_actions(table, b, "flight.", none), "flight.cinematic_next"));
    keys_offer views;
    views.cinematic = true;
    EXPECT_TRUE(has(keys_page_actions(table, b, "flight.", views), "flight.cinematic_next"));
    EXPECT_EQ(binding_label("flight.cinematic_next"), "Cinematic view");
}

TEST(controls, the_keys_page_offers_the_thruster_keys_where_a_craft_has_thrusters) {
    const auto has = [](const std::vector<std::string>& v, const char* a) {
        return std::find(v.begin(), v.end(), a) != v.end();
    };
    const auto table = binding_table();
    const auto b = default_bindings();
    keys_offer none;
    EXPECT_FALSE(has(keys_page_actions(table, b, "flight.", none), "flight.sway_left"));
    keys_offer craft;
    craft.thrusters = true;
    EXPECT_TRUE(has(keys_page_actions(table, b, "flight.", craft), "flight.sway_left"));
}

TEST(controls, the_controls_page_lists_what_the_program_does) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/docs/controls.md");
    ASSERT_TRUE(in.good()) << "docs/controls.md is missing";
    std::stringstream text;
    text << in.rdbuf();
    EXPECT_NE(text.str().find(controls_markdown()), std::string::npos)
        << "docs/controls.md is out of date: put `starspeed --controls` at the end of it";
}

TEST(controls, the_mouse_buttons_do_not_leave_a_fight) {
    const auto b = default_bindings();
    for (const auto& code : b.codes("flight.navigate"))
        EXPECT_FALSE(code.starts_with("mouse:")) << code << " would end the fight when it is clicked";
    EXPECT_TRUE(binding_conflicts(b).empty());
}

namespace {
/// Opens another of itself on Return, and counts what it sees of the fire key.
class opener final : public starspeed::games::ui::screen {
public:
    std::string_view name() const override { return "opener"; }
    explicit opener(int& fired) : fired_(fired) {}
    starspeed::games::ui::screen_action update(starspeed::games::ui::screen_context& ctx) override {
        using starspeed::games::ui::screen_action;
        if (ctx.input.code_down("key:space"))
            ++fired_;
        if (ctx.input.code_pressed("key:return"))
            return screen_action::push(std::make_unique<opener>(fired_));
        return screen_action::none();
    }
    void draw(starspeed::games::ui::screen_context&) override {}

private:
    int& fired_;
};
} // namespace

TEST(session, a_key_held_as_a_screen_opens_does_nothing_there_until_pressed_again) {
    using starspeed::input::input_event;
    starspeed::games::session session({}, starspeed::games::ui::default_bindings());
    int fired = 0;
    session.screens().push(std::make_unique<opener>(fired));
    const auto key = [&](const char* code, bool down) {
        session.feed({input_event::kind::button, code, down, 0, 0});
    };
    key("key:space", true);
    session.tick();
    EXPECT_EQ(fired, 1);
    key("key:return", true);
    session.tick(); // (the first screen sees both, and opens the second)
    EXPECT_EQ(fired, 2);
    session.tick();
    session.tick();
    EXPECT_EQ(fired, 2) << "the second screen has not seen the key go down";
    key("key:space", false);
    key("key:space", true);
    session.tick();
    EXPECT_EQ(fired, 3);
}
