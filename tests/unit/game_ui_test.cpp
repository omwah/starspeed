#include "games/common/hooks/events.h"
#include "games/common/hooks/script_requests.h"
#include "games/common/session.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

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

namespace {

/// The splitting of a word wider than the line as it was first written, a piece at a time with
/// every start measured afresh: the faster one must give the same lines.
std::vector<std::string> wrap_as_first_written(const render::renderer& r, const content::font& font,
                                               std::string_view text, int max_width) {
    std::vector<std::string> lines;
    std::string line;
    auto width_of = [&](const std::string& s) { return r.text_width(font, s); };
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '\n') {
            lines.push_back(line);
            line.clear();
            ++i;
            continue;
        }
        if (text[i] == ' ') {
            ++i;
            continue;
        }
        std::size_t j = i;
        while (j < text.size() && text[j] != ' ' && text[j] != '\n')
            ++j;
        std::string word(text.substr(i, j - i));
        i = j;
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (width_of(candidate) <= max_width) {
            line = candidate;
            continue;
        }
        if (!line.empty()) {
            lines.push_back(line);
            line.clear();
        }
        while (!word.empty() && width_of(word) > max_width) {
            std::size_t cut = 1;
            while (cut < word.size() && width_of(word.substr(0, cut + 1)) <= max_width)
                ++cut;
            lines.push_back(word.substr(0, cut));
            word.erase(0, cut);
        }
        line = word;
    }
    if (!line.empty() || lines.empty())
        lines.push_back(line);
    return lines;
}

} // namespace

TEST(wrap_text, splits_long_words_as_it_always_has_and_in_about_their_length) {
    render::indexed_renderer r;
    // (Letters of widths 1 to 9 pixels, a font three pixels to a unit, and colour codes that take
    // no room: every way a start's width is rounded.)
    content::font font = make_font();
    font.fixed_width = 0;
    font.detail = 3;
    for (int c = 0; c < 26; ++c)
        font.widths.push_back(c % 9);
    std::mt19937 random(7);
    const std::string letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ  \n\x81";
    for (int round = 0; round < 3000; ++round) {
        std::string text(random() % 60, ' ');
        for (auto& c : text)
            c = letters[random() % letters.size()];
        const int width = static_cast<int>(random() % 30);
        EXPECT_EQ(wrap_text(r, font, text, width), wrap_as_first_written(r, font, text, width))
            << "\"" << text << "\" in " << width;
    }
    // A word of a million letters in a line of one: a piece a letter, soon.
    const std::string long_word(1000000, 'B');
    const auto start = std::chrono::steady_clock::now();
    const auto lines = wrap_text(r, make_font(), long_word, 1);
    EXPECT_EQ(lines.size(), long_word.size());
    EXPECT_LT(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(),
              20.0);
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

TEST(controls, a_rooms_keys_clash_with_the_menus_arrows_it_reads_but_not_with_their_choosing) {
    // (A room reads its own actions and the menus' arrows, which go through what is pointed at.)
    auto b = default_bindings();
    b.set("room.act", {"key:down"});
    const auto clashes = binding_conflicts(b);
    ASSERT_EQ(clashes.size(), 1u);
    EXPECT_EQ(clashes[0], "key:down is bound to both room.act and ui.down");
    EXPECT_EQ(actions_sharing(b, "room.act", binding_table()),
              (std::vector<std::string>{"ui.down"}));
    // Return is the menus' choice and a room's act, which are never read on one screen.
    EXPECT_TRUE(actions_sharing(default_bindings(), "room.act", binding_table()).empty());
}

TEST(controls, the_keys_that_play_an_actor_are_offered_only_where_a_room_has_them) {
    const auto has = [](const std::vector<std::string>& v, const char* a) {
        return std::find(v.begin(), v.end(), a) != v.end();
    };
    keys_offer offer;
    const auto b = default_bindings();
    EXPECT_FALSE(has(keys_page_actions(binding_table(), b, "room.", offer), "room.jump"));
    offer.played_rooms = true;
    EXPECT_TRUE(has(keys_page_actions(binding_table(), b, "room.", offer), "room.jump"));
    EXPECT_TRUE(has(keys_page_actions(binding_table(), b, "room.", offer), "room.act_near"));
    // (The space bar is the act key's too, which the room tells apart.)
    EXPECT_TRUE(binding_conflicts(b).empty());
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

TEST(controls, an_action_a_game_leaves_out_has_no_keys_and_is_neither_offered_nor_shared) {
    action_registry actions;
    actions.leave_out("flight.fighter");
    ASSERT_TRUE(actions.set_defaults("a game", "flight.heave_up", {"key:f"}));
    EXPECT_TRUE(actions.defaults().codes("flight.fighter").empty());
    keys_offer all;
    all.thrusters = true;
    // (A player who chose a key for it in another game still has the choice in the settings.)
    auto bound = actions.defaults();
    bound.set("flight.fighter", {"key:f"});
    const auto offered = keys_page_actions(actions.table(), bound, "flight.", all);
    EXPECT_EQ(std::ranges::find(offered, "flight.fighter"), offered.end());
    EXPECT_NE(std::ranges::find(offered, "flight.heave_up"), offered.end());
    EXPECT_TRUE(binding_conflicts(bound, actions.table()).empty());
    EXPECT_TRUE(actions_sharing(bound, "flight.heave_up", actions.table()).empty());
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

namespace {

namespace hooks = starspeed::games::hooks;

/// A screen of a test: its name, what it asks for at its next update (once), and whether it takes
/// requests.
class scripted final : public starspeed::games::ui::screen {
public:
    explicit scripted(std::string name, bool takes = false)
        : name_(std::move(name)), takes_(takes) {}
    std::string_view name() const override { return name_; }
    starspeed::games::ui::screen_action update(starspeed::games::ui::screen_context&) override {
        ++updates;
        if (!next)
            return starspeed::games::ui::screen_action::none();
        return std::exchange(next, nullptr)();
    }
    void draw(starspeed::games::ui::screen_context&) override {}
    bool takes_requests() const override { return takes_; }
    bool holds_a_fight() const override { return fight; }
    bool is_a_cockpit() const override { return name_ == "cockpit"; }
    starspeed::games::ui::screen_action open_page(starspeed::games::ui::screen_context&,
                                                  std::unique_ptr<screen> page) override {
        ++pages;
        return starspeed::games::ui::screen_action::push(std::move(page));
    }

    std::function<starspeed::games::ui::screen_action()> next;
    int updates = 0, pages = 0;
    bool fight = false;

private:
    std::string name_;
    bool takes_;
};

/// A session whose screens' coming and going is written down, as `opened <name>` and `closed
/// <name>`.
struct told_session {
    starspeed::ext::event_bus events;
    starspeed::games::session session{{}, starspeed::games::ui::default_bindings()};
    std::vector<std::string> told;
    told_session() {
        session.set_events(&events);
        events.subscribe<hooks::screen_opened>([this](hooks::screen_opened& e) {
            told.push_back("opened " + e.name + (e.resumed ? " resumed" : ""));
        });
        events.subscribe<hooks::screen_closed>([this](hooks::screen_closed& e) {
            told.push_back("closed " + e.name + (e.resumed ? " resumed" : ""));
        });
    }
    scripted& top() { return *dynamic_cast<scripted*>(session.screens().top()); }
    std::vector<std::string> take() { return std::exchange(told, {}); }
};

} // namespace

TEST(session, tells_each_screen_once_as_it_comes_and_once_as_it_goes) {
    using starspeed::games::ui::screen_action;
    told_session s;
    s.session.screens().push(std::make_unique<scripted>("main_menu"));
    s.session.screens().push(std::make_unique<scripted>("credits"));
    EXPECT_TRUE(s.told.empty()) << "told from the tick's code only";
    s.session.tick();
    EXPECT_EQ(s.take(), (std::vector<std::string>{"opened main_menu", "opened credits"}))
        << "the screens the game starts with, from the bottom up, as the first tick runs";
    s.session.tick();
    EXPECT_TRUE(s.take().empty()) << "nothing more while nothing changes";
    s.top().next = [] { return screen_action::pop(); };
    s.session.tick();
    EXPECT_EQ(s.take(), std::vector<std::string>{"closed credits"});
    s.top().next = [] { return screen_action::push(std::make_unique<scripted>("chart")); };
    s.session.tick();
    EXPECT_EQ(s.take(), std::vector<std::string>{"opened chart"});
    s.top().next = [] { return screen_action::replace(std::make_unique<scripted>("cockpit")); };
    s.session.tick();
    EXPECT_EQ(s.take(), (std::vector<std::string>{"closed chart", "opened cockpit"}));
    s.top().next = [] { return screen_action::push(std::make_unique<scripted>("talk")); };
    s.session.tick();
    s.take();
    s.top().next = [] { return screen_action::restart(std::make_unique<scripted>("main_menu")); };
    s.session.tick();
    EXPECT_EQ(s.take(), (std::vector<std::string>{"closed talk", "closed cockpit",
                                                  "closed main_menu", "opened main_menu"}))
        << "the topmost first; what leaves before what comes";
    s.top().next = [] { return screen_action::quit(); };
    EXPECT_FALSE(s.session.tick());
    EXPECT_EQ(s.take(), std::vector<std::string>{"closed main_menu"});
}

/// The screen a load resumes at, marked as the campaign marks it.
std::unique_ptr<scripted> loaded_screen(const char* name) {
    auto made = std::make_unique<scripted>(name);
    made->mark_opened_by_load();
    return made;
}

TEST(session, tells_a_loaded_games_screen_as_resumed_and_not_the_screens_it_put_aside) {
    using starspeed::games::ui::screen_action;
    told_session s;
    s.session.screens().push(std::make_unique<scripted>("cockpit"));
    s.session.screens().push(std::make_unique<scripted>("pause_menu"));
    s.session.tick();
    s.take();
    std::vector<std::string> order;
    s.events.subscribe<hooks::game_loaded>(
        [&](hooks::game_loaded&) { order.push_back("game_loaded"); });
    s.events.subscribe<hooks::screen_opened>(
        [&](hooks::screen_opened& e) { order.push_back("opened " + e.name); });
    s.top().next = [&] {
        s.events.publish(hooks::game_loaded{});
        return screen_action::restart(loaded_screen("cockpit"));
    };
    s.session.tick();
    EXPECT_EQ(s.take(), std::vector<std::string>{"opened cockpit resumed"});
    EXPECT_EQ(order, (std::vector<std::string>{"game_loaded", "opened cockpit"}));
    // What it opens later is told as ever; leaving the loaded screen tells it was resumed.
    s.top().next = [] { return screen_action::push(std::make_unique<scripted>("chart")); };
    s.session.tick();
    s.top().next = [] { return screen_action::pop(); };
    s.session.tick();
    s.top().next = [] { return screen_action::pop(); };
    s.session.tick();
    EXPECT_EQ(s.take(),
              (std::vector<std::string>{"opened chart", "closed chart", "closed cockpit resumed"}));
}

// As the title's Load game does it: the dialog takes the game and leaves in the load's tick; the
// menu under it puts the loaded screen up ticks later (after its rush of stars).
TEST(session, tells_the_screen_of_a_game_loaded_from_the_title_as_resumed_when_it_comes) {
    using starspeed::games::ui::screen_action;
    told_session s;
    s.session.screens().push(std::make_unique<scripted>("main_menu"));
    s.session.tick();
    s.top().next = [] { return screen_action::push(std::make_unique<scripted>("file_dialog")); };
    s.session.tick();
    EXPECT_EQ(s.take(), (std::vector<std::string>{"opened main_menu", "opened file_dialog"}));
    s.top().next = [&] {
        s.events.publish(hooks::game_loaded{});
        return screen_action::pop();
    };
    s.session.tick();
    s.session.tick();
    EXPECT_TRUE(s.take().empty()) << "the dialog was of the game left: it is not told closed";
    s.top().next = [] { return screen_action::push(loaded_screen("cockpit")); };
    s.session.tick();
    EXPECT_EQ(s.take(), std::vector<std::string>{"opened cockpit resumed"});
}

// As the pause menu's Load game does it: the dialog leaves in the load's tick, the pause menu
// starts the screens afresh at the title the next tick, and the title puts the loaded screen up
// later.
TEST(session, tells_no_screen_of_the_game_left_by_a_load_from_the_pause_menu) {
    using starspeed::games::ui::screen_action;
    told_session s;
    s.session.screens().push(std::make_unique<scripted>("cockpit"));
    s.session.tick();
    s.top().next = [] { return screen_action::push(std::make_unique<scripted>("pause_menu")); };
    s.session.tick();
    s.top().next = [] { return screen_action::push(std::make_unique<scripted>("file_dialog")); };
    s.session.tick();
    s.take();
    std::vector<std::string> order;
    s.events.subscribe<hooks::game_loaded>(
        [&](hooks::game_loaded&) { order.push_back("game_loaded"); });
    s.events.subscribe<hooks::screen_closed>(
        [&](hooks::screen_closed& e) { order.push_back("closed " + e.name); });
    s.top().next = [&] {
        s.events.publish(hooks::game_loaded{});
        return screen_action::pop();
    };
    s.session.tick();
    s.top().next = [] { return screen_action::restart(std::make_unique<scripted>("main_menu")); };
    s.session.tick();
    s.session.tick();
    s.top().next = [] { return screen_action::push(loaded_screen("cockpit")); };
    s.session.tick();
    EXPECT_EQ(s.take(), (std::vector<std::string>{"opened main_menu", "opened cockpit resumed"}));
    EXPECT_EQ(order, std::vector<std::string>{"game_loaded"})
        << "no screen of the game left is told closed after the load";
    // The title on the way is a screen of the loaded game's: its leaving is told.
    s.session.screens().pop();
    s.session.screens().pop();
    s.session.tick();
    EXPECT_EQ(s.take(), (std::vector<std::string>{"closed cockpit resumed", "closed main_menu"}));
}

TEST(session, tells_a_listener_that_comes_later_of_the_screens_that_change_from_then_on) {
    starspeed::ext::event_bus events;
    starspeed::games::session session({}, starspeed::games::ui::default_bindings());
    session.set_events(&events);
    session.screens().push(std::make_unique<scripted>("main_menu"));
    session.tick();
    // (The screens are kept count of whoever listens, for what they tell of the game.)
    std::vector<std::string> told;
    events.subscribe<hooks::screen_opened>(
        [&](hooks::screen_opened& e) { told.push_back(e.name); });
    session.screens().push(std::make_unique<scripted>("credits"));
    session.tick();
    EXPECT_EQ(told, std::vector<std::string>{"credits"});
}

TEST(session, tells_what_a_screen_tells_of_the_game_once_in_its_order_and_as_it_goes) {
    using starspeed::games::ui::screen_action;
    told_session s;
    s.session.screens().push(std::make_unique<scripted>("chart"));
    s.session.tick();
    s.take();
    s.top().next = [&] {
        auto next = std::make_unique<scripted>("cockpit");
        // (Given out of their order: told by it, after the screen's own `screen_opened`.)
        next->tell_when_shown(3, [&] { s.told.push_back("cockpit_opened"); });
        next->tell_when_shown(1, [&] { s.told.push_back("arrived"); });
        next->tell_when_shown(0, [&] { s.told.push_back("drive_exit"); });
        next->tell_when_closed([&] { s.told.push_back("cockpit gone"); });
        return screen_action::replace(std::move(next));
    };
    s.session.tick();
    EXPECT_EQ(s.take(), (std::vector<std::string>{"closed chart", "opened cockpit", "drive_exit",
                                                  "arrived", "cockpit_opened"}));
    s.top().next = [] { return screen_action::push(std::make_unique<scripted>("pause_menu")); };
    s.session.tick();
    s.top().next = [] { return screen_action::pop(); };
    s.session.tick();
    EXPECT_EQ(s.take(), (std::vector<std::string>{"opened pause_menu", "closed pause_menu"}))
        << "told once: the cockpit coming back from under a page is not told again";
    s.top().next = [] { return screen_action::pop(); };
    s.session.tick();
    EXPECT_EQ(s.take(), (std::vector<std::string>{"closed cockpit", "cockpit gone"}));
}

TEST(session, tells_nothing_of_the_game_for_a_screen_a_load_opens_or_one_it_leaves) {
    using starspeed::games::ui::screen_action;
    // (Nobody listens to the screens: what they tell of the game is told all the same.)
    starspeed::ext::event_bus events;
    starspeed::games::session session({}, starspeed::games::ui::default_bindings());
    session.set_events(&events);
    std::vector<std::string> told;
    auto chart = std::make_unique<scripted>("chart");
    chart->tell_when_shown(3, [&] { told.push_back("chart_opened"); });
    chart->tell_when_closed([&] { told.push_back("chart_closed"); });
    session.screens().push(std::move(chart));
    session.tick();
    EXPECT_EQ(told, std::vector<std::string>{"chart_opened"});
    auto& top = *dynamic_cast<scripted*>(session.screens().top());
    top.next = [&] {
        events.publish(hooks::game_loaded{});
        auto resumed = loaded_screen("cockpit");
        resumed->tell_when_shown(3, [&] { told.push_back("cockpit_opened"); });
        resumed->tell_when_closed([&] { told.push_back("cockpit gone"); });
        return screen_action::restart(std::move(resumed));
    };
    session.tick();
    session.screens().pop();
    session.tick();
    EXPECT_EQ(told, std::vector<std::string>{"chart_opened"})
        << "neither the chart the load left nor the cockpit it opened tells of the game";
}

TEST(session, a_scene_placed_at_a_moment_goes_first_over_any_screen_one_at_a_time) {
    using starspeed::games::ui::screen_action;
    using kind = hooks::script_request::kind;
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    scripted* last = nullptr; // (the last made)
    s.session.set_requests(requests,
                           [&](const hooks::script_request& r, std::string&) {
                               auto made = std::make_unique<scripted>(r.name);
                               last = made.get();
                               return made;
                           });
    const auto placed = [](const char* name, const char* where) {
        hooks::script_request r{kind::scene3d, name, 0, {}, {}, -1, "m", 0};
        r.place = where;
        return r;
    };
    // A screen that takes no requests: what is asked waits; a scene placed goes ahead of it, is
    // opened over it, and the next placed waits while that one is on top.
    s.session.screens().push(std::make_unique<scripted>("page"));
    s.session.tick();
    s.take();
    requests->ask({kind::screen, "asked", 0, {}, {}, -1, "m", 0});
    requests->ask(placed("first", "after"));
    requests->ask(placed("second", "after"));
    ASSERT_EQ(requests->openings().size(), 3u);
    EXPECT_EQ(requests->openings()[0].name, "first");
    EXPECT_EQ(requests->openings()[1].name, "second");
    s.session.tick();
    EXPECT_EQ(s.session.screens().names(), (std::vector<std::string>{"page", "first"}));
    s.top().next = [] { return screen_action::pop(); };
    s.session.tick();
    EXPECT_EQ(s.session.screens().names(), (std::vector<std::string>{"page", "second"}));
    s.top().next = [] { return screen_action::pop(); };
    s.session.tick();
    EXPECT_EQ(s.session.screens().names(), std::vector<std::string>{"page"})
        << "what was asked waits for a safe point";
    EXPECT_EQ(requests->openings().size(), 1u);
    s.take();
    // Placed before what a moment led to: a screen just come, told of nothing, is held back until
    // the scene has ended, and is told of then.
    s.top().next = [&] {
        requests->ask(placed("before", "before"));
        return screen_action::push(std::make_unique<scripted>("next"));
    };
    s.session.tick();
    EXPECT_EQ(s.session.screens().names(), (std::vector<std::string>{"page", "before"}));
    EXPECT_EQ(s.take(), std::vector<std::string>{"opened before"});
    last->next = [] { return screen_action::pop(); };
    s.session.tick();
    EXPECT_EQ(s.session.screens().names(), (std::vector<std::string>{"page", "next"}));
    EXPECT_EQ(s.take(), (std::vector<std::string>{"closed before", "opened next"}));
    // Placed after it: the scene is its first page. And never while a fight is on.
    s.top().next = [&] {
        requests->ask(placed("after", "after"));
        auto cockpit = std::make_unique<scripted>("cockpit");
        cockpit->fight = true;
        return screen_action::push(std::move(cockpit));
    };
    s.session.tick();
    EXPECT_EQ(s.session.screens().names(), (std::vector<std::string>{"page", "next", "cockpit"}));
    dynamic_cast<scripted*>(s.session.screens().top())->fight = false;
    s.session.tick();
    EXPECT_EQ(s.session.screens().names(),
              (std::vector<std::string>{"page", "next", "cockpit", "after"}));
    last->next = [] { return screen_action::pop(); };
    s.session.tick();
    // Placed before (or instead) while a fight is on, it waits for the fight's end, and then holds
    // back nothing and replaces nothing: it goes over whatever has come by then.
    s.top().fight = true;
    int replaced = 0;
    auto deferred = placed("deferred", "instead");
    deferred.replaced = [&] { ++replaced; };
    requests->ask(std::move(deferred));
    s.session.tick();
    EXPECT_EQ(s.session.screens().names(), (std::vector<std::string>{"page", "next", "cockpit"}));
    s.top().next = [] { return screen_action::replace(std::make_unique<scripted>("later")); };
    s.session.tick();
    EXPECT_EQ(s.session.screens().names(),
              (std::vector<std::string>{"page", "next", "later", "deferred"}))
        << "over the screen that came, which is not held back";
    EXPECT_EQ(replaced, 0);
}

TEST(session, opens_what_scripts_ask_for_at_a_safe_point_in_the_order_asked) {
    using starspeed::games::ui::screen_action;
    using kind = hooks::script_request::kind;
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    std::vector<std::string> made;
    s.session.set_requests(requests,
                           [&](const hooks::script_request& r,
                               std::string& why) -> std::unique_ptr<starspeed::games::ui::screen> {
                               made.push_back(r.name);
                               if (r.name == "none") {
                                   why = "there is no screen named \"none\"";
                                   return nullptr;
                               }
                               return std::make_unique<scripted>(r.name, r.name == "chart");
                           });
    // A fight: it takes no requests, and what is asked waits.
    s.session.screens().push(std::make_unique<scripted>("cockpit"));
    s.session.tick();
    s.take();
    requests->ask({kind::screen, "none", 0, {}, {}, -1, "m", 0});
    requests->ask({kind::screen, "chart", 0, {}, {}, -1, "m", 0});
    requests->ask({kind::screen, "trade", 0, {}, {}, -1, "m", 0});
    requests->ask({kind::screen, "engine_room", 0, {}, {}, -1, "m", 0});
    for (int i = 0; i < 3; ++i)
        s.session.tick();
    EXPECT_TRUE(made.empty());
    EXPECT_TRUE(s.take().empty());
    // The fight is over: the screen on display takes them (a quiet cockpit). The one that cannot be
    // made is passed over; the chart takes the next too; the trading page does not, so the last
    // waits.
    s.session.screens().pop();
    s.session.screens().push(std::make_unique<scripted>("cockpit", true));
    s.session.tick();
    EXPECT_EQ(made, (std::vector<std::string>{"none", "chart", "trade"}));
    EXPECT_EQ(s.take(), (std::vector<std::string>{"closed cockpit", "opened cockpit",
                                                  "opened chart", "opened trade"}));
    EXPECT_EQ(s.session.screens().names(), (std::vector<std::string>{"cockpit", "chart", "trade"}));
    EXPECT_EQ(dynamic_cast<scripted*>(s.session.screens().at(0))->pages, 1)
        << "opened as the cockpit opens a page";
    s.top().next = [] { return screen_action::pop(); };
    s.session.tick();
    EXPECT_EQ(made.back(), "engine_room") << "opened over the chart once the trade page has gone";
    EXPECT_EQ(s.session.screens().names(),
              (std::vector<std::string>{"cockpit", "chart", "engine_room"}));
    EXPECT_FALSE(requests->openings_waiting());
    // A saved game being loaded drops what waits; what its handlers ask for is kept.
    requests->ask({kind::screen, "left", 0, {}, {}, -1, "m", 0});
    s.events.subscribe<hooks::game_loaded>(
        [&](hooks::game_loaded&) { requests->ask({kind::talk, "", 4, {}, {}, -1, "m", 0}); });
    s.events.publish(hooks::game_loaded{});
    ASSERT_EQ(requests->openings().size(), 1u);
    EXPECT_EQ(requests->openings().front().species, 4);
}

TEST(session,
     plays_what_scripts_ask_to_hear_at_the_end_of_the_tick_and_opens_nothing_without_a_maker) {
    using kind = hooks::script_request::kind;
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    s.session.set_requests(requests, nullptr);
    int ends = 0;
    requests->on_end_tick([&] { ++ends; });
    s.session.screens().push(std::make_unique<scripted>("chart", true));
    requests->ask({kind::sound, "effect.ui.confirm", 0, {}, {}, -1, "m", 0});
    requests->ask({kind::screen, "trade", 0, {}, {}, -1, "m", 0});
    s.session.tick();
    EXPECT_EQ(ends, 1);
    EXPECT_TRUE(requests->take_presentation().empty())
        << "played (with no sound, nothing is heard)";
    EXPECT_EQ(requests->openings().size(), 1u) << "a walk reports it";
    EXPECT_EQ(s.session.screens().names(), std::vector<std::string>{"chart"});
}

TEST(session, drops_what_a_game_left_behind_asked_for_and_keeps_what_the_next_one_asks) {
    using starspeed::games::ui::screen_action;
    using kind = hooks::script_request::kind;
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    s.session.set_requests(requests, [](const hooks::script_request&, std::string&) {
        return std::unique_ptr<starspeed::games::ui::screen>();
    });
    const auto ask = [&](const char* name) {
        requests->ask({kind::screen, name, 0, {}, {}, -1, "m", 0});
    };
    const auto waiting = [&] {
        std::vector<std::string> names;
        for (const auto& r : requests->openings())
            names.push_back(r.name);
        return names;
    };
    // A game is lost with a request waiting over its fight; back to the title, it is dropped. What
    // a handler asks as the title opens (in the tick of the restart) is kept.
    s.session.screens().push(std::make_unique<scripted>("cockpit"));
    s.session.tick();
    ask("left_by_the_lost_game");
    s.session.tick();
    bool asked_once = false;
    s.events.subscribe<hooks::screen_opened>([&](hooks::screen_opened& e) {
        if (e.name == "main_menu" && !std::exchange(asked_once, true))
            ask("asked_as_the_title_opens");
    });
    s.top().next = [] { return screen_action::restart(std::make_unique<scripted>("main_menu")); };
    s.session.tick();
    EXPECT_EQ(waiting(), std::vector<std::string>{"asked_as_the_title_opens"});
    // A new game drops what was asked before it, and keeps what its game_started handlers ask.
    s.events.subscribe<hooks::game_started>(
        [&](hooks::game_started&) { ask("asked_as_it_starts"); });
    s.events.publish(hooks::game_started{1});
    EXPECT_EQ(waiting(), std::vector<std::string>{"asked_as_it_starts"});
    // A load from the pause menu goes through the title: what its game_loaded handlers ask is kept
    // over that restart.
    s.events.subscribe<hooks::game_loaded>([&](hooks::game_loaded&) { ask("asked_as_it_loads"); });
    s.top().next = [&] {
        s.events.publish(hooks::game_loaded{});
        return screen_action::none();
    };
    s.session.tick();
    s.top().next = [] { return screen_action::restart(std::make_unique<scripted>("main_menu")); };
    s.session.tick();
    EXPECT_EQ(waiting(), std::vector<std::string>{"asked_as_it_loads"});
    // Once the loaded screen has come, going back to the title drops it.
    s.top().next = [] { return screen_action::push(loaded_screen("cockpit")); };
    s.session.tick();
    s.top().next = [] { return screen_action::restart(std::make_unique<scripted>("main_menu")); };
    s.session.tick();
    EXPECT_TRUE(waiting().empty());
}

TEST(session, says_a_fight_is_on_while_a_screen_on_the_stack_holds_one) {
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    EXPECT_FALSE(requests->fight_on());
    s.session.set_requests(requests, nullptr);
    s.session.screens().push(std::make_unique<scripted>("cockpit"));
    EXPECT_FALSE(requests->fight_on());
    s.top().fight = true;
    s.session.screens().push(std::make_unique<scripted>("pause_menu"));
    EXPECT_TRUE(requests->fight_on()) << "a page over the fight: the fight is still on";
    s.session.screens().pop();
    s.top().fight = false;
    EXPECT_FALSE(requests->fight_on());
    {
        starspeed::games::session other({}, starspeed::games::ui::default_bindings());
        other.set_requests(requests, nullptr);
    }
    EXPECT_FALSE(requests->fight_on()) << "a session that is gone is not asked";
}

TEST(session, settles_the_tick_the_quit_prompt_opens_in) {
    using kind = hooks::script_request::kind;
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    s.session.set_requests(requests, nullptr);
    s.session.set_quit_prompt([](bool) { return std::make_unique<scripted>("quit_prompt"); });
    int ends = 0;
    requests->on_end_tick([&] { ++ends; });
    s.session.screens().push(std::make_unique<scripted>("chart"));
    s.session.tick();
    s.take();
    ends = 0;
    requests->ask({kind::sound, "effect.ui.confirm", 0, {}, {}, -1, "m", 0});
    s.session.feed({starspeed::input::input_event::kind::button, "key:left_alt", true, 0, 0});
    s.session.feed({starspeed::input::input_event::kind::button, "key:q", true, 0, 0});
    s.session.tick();
    ASSERT_EQ(s.session.screens().top()->name(), "quit_prompt");
    EXPECT_EQ(ends, 1) << "the scripts' own events are delivered in that tick";
    EXPECT_TRUE(requests->take_presentation().empty()) << "and its sounds are played";
    EXPECT_EQ(s.take(), std::vector<std::string>{"opened quit_prompt"});
}

// As Alt-L on a page does it: the dialog loads in one tick, and the page starts the screens afresh
// with the loaded screen the next. Twice in a row: the screen the first load resumed at is still
// under the page at the second.
TEST(session, keeps_what_a_load_asks_over_the_restart_a_page_makes_and_over_a_second_load) {
    using starspeed::games::ui::screen_action;
    using kind = hooks::script_request::kind;
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    s.session.set_requests(requests, nullptr);
    s.events.subscribe<hooks::game_loaded>([&](hooks::game_loaded&) {
        requests->ask({kind::screen, "asked", 0, {}, {}, -1, "m", 0});
    });
    s.session.screens().push(std::make_unique<scripted>("cockpit"));
    s.session.screens().push(std::make_unique<scripted>("chart"));
    s.session.tick();
    for (int load = 1; load <= 2; ++load) {
        SCOPED_TRACE(load);
        s.top().next = [&] {
            s.events.publish(hooks::game_loaded{});
            return screen_action::none();
        };
        s.session.tick();
        s.top().next = [] { return screen_action::restart(loaded_screen("cockpit")); };
        s.session.tick();
        ASSERT_EQ(requests->openings().size(), 1u) << "what game_loaded's handler asked is kept";
        requests->drop_openings();
        s.top().next = [] { return screen_action::push(std::make_unique<scripted>("chart")); };
        s.session.tick();
    }
    // Back to the title afterwards, what waits is dropped: the load is over.
    requests->ask({kind::screen, "left", 0, {}, {}, -1, "m", 0});
    s.session.tick();
    s.top().next = [] { return screen_action::restart(std::make_unique<scripted>("main_menu")); };
    s.session.tick();
    EXPECT_FALSE(requests->openings_waiting());
}

TEST(session, opens_nothing_over_a_screen_that_takes_requests_while_one_under_it_holds_a_fight) {
    using kind = hooks::script_request::kind;
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    std::vector<std::string> made;
    s.session.set_requests(requests,
                           [&](const hooks::script_request& r,
                               std::string&) -> std::unique_ptr<starspeed::games::ui::screen> {
                               made.push_back(r.name);
                               return std::make_unique<scripted>(r.name);
                           });
    s.session.screens().push(std::make_unique<scripted>("cockpit"));
    s.top().fight = true;
    s.session.screens().push(std::make_unique<scripted>("chart", true));
    requests->ask({kind::screen, "talk", 0, {}, {}, -1, "m", 0});
    for (int i = 0; i < 3; ++i)
        s.session.tick();
    EXPECT_TRUE(made.empty()) << "the chart over the fight takes nothing";
    dynamic_cast<scripted*>(s.session.screens().at(0))->fight = false;
    s.session.tick();
    EXPECT_EQ(made, std::vector<std::string>{"talk"}) << "the fight is over";
}

TEST(session, drops_a_request_wanted_only_where_it_was_asked_once_the_ship_has_left) {
    using kind = hooks::script_request::kind;
    hooks::script_requests requests;
    bool there = true, fight = false;
    requests.set_fight_probe([&] { return fight; });
    const auto ask = [&](const char* name, bool only_here) {
        hooks::script_request r{kind::room, name, 0, {}, {}, -1, "m", 0};
        if (only_here)
            r.still = [&] { return there; };
        requests.ask(std::move(r));
    };
    ask("kept", false);
    ask("here", true);
    requests.drop_unwanted();
    EXPECT_EQ(requests.openings().size(), 2u);
    there = false;
    requests.drop_unwanted();
    ASSERT_EQ(requests.openings().size(), 1u);
    EXPECT_EQ(requests.openings().front().name, "kept");
    there = true;
    ask("here", true);
    fight = true;
    requests.drop_unwanted();
    ASSERT_EQ(requests.openings().size(), 1u);
    EXPECT_EQ(requests.openings().front().name, "kept");
}

TEST(session, counts_no_fight_of_the_game_a_load_leaves) {
    using starspeed::games::ui::screen_action;
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    s.session.set_requests(requests, nullptr);
    s.session.screens().push(std::make_unique<scripted>("cockpit"));
    s.top().fight = true;
    s.session.screens().push(std::make_unique<scripted>("pause_menu"));
    s.session.tick();
    ASSERT_TRUE(requests->fight_on());
    std::vector<bool> on_at_load;
    s.events.subscribe<hooks::game_loaded>(
        [&](hooks::game_loaded&) { on_at_load.push_back(requests->fight_on()); });
    s.top().next = [&] {
        s.events.publish(hooks::game_loaded{});
        return screen_action::restart(loaded_screen("cockpit"));
    };
    s.session.tick();
    EXPECT_EQ(on_at_load, std::vector<bool>{false})
        << "the old game's fight is not the loaded one's";
    EXPECT_FALSE(requests->fight_on());
    // A fight of the loaded game's counts.
    s.top().fight = true;
    EXPECT_TRUE(requests->fight_on());
}

TEST(session, asks_only_the_topmost_cockpit_whether_a_fight_is_on) {
    told_session s;
    auto requests = std::make_shared<hooks::script_requests>();
    s.session.set_requests(requests, nullptr);
    // A cockpit left with its fight set up (ships at peace at a station), the chart, and the
    // cockpit of the system the ship has flown to since: no fight is on.
    s.session.screens().push(std::make_unique<scripted>("cockpit"));
    s.top().fight = true;
    s.session.screens().push(std::make_unique<scripted>("chart", true));
    EXPECT_TRUE(requests->fight_on()) << "the chart over the fight's cockpit";
    s.session.screens().push(std::make_unique<scripted>("cockpit", true));
    EXPECT_FALSE(requests->fight_on());
    s.session.screens().push(std::make_unique<scripted>("pause_menu"));
    EXPECT_FALSE(requests->fight_on()) << "a page over the quiet cockpit";
    s.session.screens().pop();
    s.top().fight = true;
    EXPECT_TRUE(requests->fight_on());
}
