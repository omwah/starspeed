// The game screens on synthetic data (no game files): a small cluster, a few strings and a
// conversation, driven through a session exactly as the launcher drives the real game.
#include "audio/cue_map.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/animation_screen.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/intro_screen.h"
#include "games/common/screens/mod_page.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/slide_screen.h"
#include "games/common/session.h"
#include "games/common/survey/survey.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/ui/ui.h"
#include "games/common/world/components.h"
#include "render/indexed_renderer.h"

#include <gtest/gtest.h>

using namespace starspeed;
using namespace starspeed::games;

namespace {

content::font make_font() {
    content::font f;
    f.first_char = 32;
    f.glyph_count = 95;
    f.height = 5;
    f.descender = 1;
    f.spacing = 1;
    f.fixed_width = 4;
    f.row_bytes = 1;
    for (int c = 0; c < 95; ++c)
        f.glyphs.push_back(std::vector<std::uint8_t>(6, 0xF0));
    return f;
}

content::cluster make_cluster() {
    content::cluster c;
    auto add = [&](const char* name, int x, int y, int species, int kind) {
        content::star_system s;
        s.name = name;
        s.x = static_cast<std::int16_t>(x), s.y = static_cast<std::int16_t>(y), s.z = 10;
        s.species = static_cast<std::uint8_t>(species);
        s.trailer = {0, 0, 0, 0, 0, static_cast<std::uint8_t>(kind)};
        s.deposits.assign(11, 0xFF);
        c.systems.push_back(s);
    };
    add("HOME BASE", 0, 0, 1, 2);
    add("EAST", 100, 0, 5, 2);
    add("NORTH", 0, 100, 0, 0xFF);
    add("FAR NORTHEAST", 100, 100, 3, 1);
    return c;
}

content::string_table make_strings() {
    content::string_table t;
    t.set("species.name.0", "BROODMASTER");
    t.set("species.name.1", "CICISBEO");
    t.set("species.name.2", "DIDINIUM");
    t.set("species.name.3", "FEL");
    t.set("hello", "Greetings, traveller. This is a rather long sentence meant to wrap onto "
                   "several lines of the window.");
    t.set("opt.peace", "WE BRING NEWS");
    t.set("opt.bye", "GOODBYE");
    t.set("reply", "Then you are welcome.");
    return t;
}

std::shared_ptr<const dialog::graph> make_graph() {
    auto g = dialog::parse_graph(nlohmann::json::parse(R"({
      "start": "hello",
      "nodes": {
        "hello": { "text": "hello", "choices": [
          { "text": "opt.peace", "target": "reply", "effects": [ { "var": "friends", "add": 1 } ] },
          { "text": "opt.bye" } ] },
        "reply": { "text": "reply" } } })"));
    EXPECT_TRUE(g);
    return std::make_shared<const dialog::graph>(*g);
}

// Puts the chart's cursor on the system with this index.
void pick(ui::screen* top, entt::entity system) {
    auto* map = dynamic_cast<screens::starmap_screen*>(top);
    ASSERT_NE(map, nullptr);
    ASSERT_TRUE(map->select(system));
}

struct fixture {
    entt::registry world;
    content::string_table strings = make_strings();
    std::vector<entt::entity> systems;
    session s{make_font(), ui::default_bindings()};
    fixture() {
        systems = spawn_cluster(world, make_cluster());
        ensure_player(world, systems[0]);
    }
    screens::environment env() { return {world, strings}; }
    std::unique_ptr<ui::screen> chart(bool with_talk = true) {
        return std::make_unique<screens::starmap_screen>(
            env(), systems,
            [this, with_talk](entt::entity e) {
                return std::make_unique<screens::system_screen>(
                    env(), e, [this, with_talk](int species) -> std::unique_ptr<ui::screen> {
                        if (!with_talk || species != 5)
                            return nullptr;
                        const auto player = *world.view<player_tag>().begin();
                        return std::make_unique<screens::dialog_screen>(
                            make_graph(), world.get<variables>(player).values, strings, "FEL");
                    });
            });
    }
};

} // namespace

TEST(species_names, come_from_the_string_table) {
    const auto t = make_strings();
    EXPECT_EQ(screens::species_name(t, 0), "NONE");
    EXPECT_EQ(screens::species_name(t, 1), "HUMAN");
    EXPECT_EQ(screens::species_name(t, 2), "BROODMASTER");
    EXPECT_EQ(screens::species_name(t, 5), "FEL");
    EXPECT_EQ(screens::species_name(t, 17), "SPECIES 17");
}

TEST(title_screen, runs_the_chosen_entry_and_skips_disabled_ones) {
    fixture f;
    std::string log;
    std::vector<screens::title_screen::entry> entries;
    entries.push_back({"OFF", false, [&] {
                           log += "off;";
                           return ui::screen_action::none();
                       }});
    entries.push_back({"FIRST", true, [&] {
                           log += "first;";
                           return ui::screen_action::none();
                       }});
    entries.push_back({"SECOND", true, [&] {
                           log += "second;";
                           return ui::screen_action::none();
                       }});
    f.s.screens().push(std::make_unique<screens::title_screen>("HEADING", std::move(entries)));
    f.s.tap("key:return"); // the cursor starts on the first enabled entry
    f.s.tap("key:down");
    f.s.tap("key:return");
    f.s.tap("key:down"); // wraps past the disabled entry back to FIRST
    f.s.tap("key:return");
    EXPECT_EQ(log, "first;second;first;");
    EXPECT_TRUE(f.s.tick());
    f.s.tap("key:escape"); // back on the title asks whether to quit
    EXPECT_EQ(f.s.screens().size(), 2u);
    f.s.tap("key:n"); // no: back where it was
    f.s.tick();
    EXPECT_EQ(f.s.screens().size(), 1u);
    f.s.tap("key:escape");
    f.s.tap("key:y");
    f.s.tick();
    EXPECT_TRUE(f.s.screens().empty());
}

TEST(title_screen, draws_its_heading_and_menu) {
    fixture f;
    std::vector<screens::title_screen::entry> entries;
    entries.push_back({"ONE", true, nullptr});
    f.s.screens().push(std::make_unique<screens::title_screen>("HEADING", std::move(entries)));
    const auto& frame = f.s.draw();
    EXPECT_TRUE(frame.valid());
    int lit = 0;
    for (auto p : frame.pixels)
        lit += p != 241; // anything drawn on the background
    EXPECT_GT(lit, 200);
}

TEST(starmap, the_cursor_starts_on_the_players_system_and_goes_through_the_systems_by_distance) {
    fixture f;
    f.s.screens().push(f.chart());
    auto* map = dynamic_cast<screens::starmap_screen*>(f.s.screens().top());
    ASSERT_NE(map, nullptr);
    EXPECT_TRUE(map->selected() == f.systems[0]); // HOME BASE
    // The nearest first (the two at a hundred: the one met later comes first), then the far one.
    f.s.tap("key:.");
    EXPECT_TRUE(map->selected() == f.systems[2]); // NORTH
    f.s.tap("key:.");
    EXPECT_TRUE(map->selected() == f.systems[1]); // EAST
    f.s.tap("key:.");
    EXPECT_TRUE(map->selected() == f.systems[3]); // FAR NORTHEAST
    f.s.tap("key:.");                             // round again
    EXPECT_TRUE(map->selected() == f.systems[0]);
    f.s.tap("key:,");                             // and back
    EXPECT_TRUE(map->selected() == f.systems[3]);
    f.s.tap("key:h"); // the home base
    EXPECT_TRUE(map->selected() == f.systems[0]);
}

TEST(starmap, escape_leaves) {
    fixture f;
    f.s.screens().push(f.chart());
    f.s.tap("key:escape");
    EXPECT_TRUE(f.s.screens().empty());
}

TEST(starmap, draws_every_system) {
    fixture f;
    f.s.screens().push(f.chart());
    const auto& frame = f.s.draw();
    int markers = 0;
    for (auto p : frame.pixels)
        markers += p >= 242 && p != 250;
    EXPECT_GT(markers, 20);
}

TEST(system_screen, offers_a_conversation_only_with_a_species_that_has_one) {
    {
        fixture f;
        f.s.screens().push(f.chart());
        pick(f.s.screens().top(), f.systems[1]); // EAST: owned by species 5, who can talk
        f.s.tap("key:return");
        ASSERT_EQ(f.s.screens().size(), 2u);
        f.s.tap("key:return"); // TALK
        EXPECT_EQ(f.s.screens().size(), 3u);
    }
    {
        fixture f;
        f.s.screens().push(f.chart());
        pick(f.s.screens().top(), f.systems[3]); // FAR NORTHEAST: species 3, nobody to talk to yet
        f.s.tap("key:return");
        ASSERT_EQ(f.s.screens().size(), 2u);
        f.s.tap("key:return"); // the cursor is on LEAVE
        EXPECT_EQ(f.s.screens().size(), 1u);
    }
    {
        fixture f;
        f.s.screens().push(f.chart(false));
        pick(f.s.screens().top(), f.systems[1]);
        f.s.tap("key:return");
        f.s.tap("key:escape"); // back from the system page
        EXPECT_EQ(f.s.screens().size(), 1u);
    }
}

TEST(dialog_screen, plays_a_conversation_and_changes_the_players_variables) {
    fixture f;
    f.s.screens().push(f.chart());
    pick(f.s.screens().top(), f.systems[1]);
    f.s.tap("key:return");
    f.s.tap("key:return");
    ASSERT_EQ(f.s.screens().size(), 3u);
    const auto frame_before = f.s.draw().pixels;
    f.s.tap("key:return"); // (the first answer)
    const auto player = *f.world.view<player_tag>().begin();
    EXPECT_EQ(f.world.get<variables>(player).get("friends"), 1);
    EXPECT_NE(f.s.draw().pixels, frame_before); // the reply is on screen now
    EXPECT_EQ(f.s.screens().size(), 3u);
    f.s.tap("key:return");               // CONTINUE: the reply node has nothing after it
    EXPECT_EQ(f.s.screens().size(), 2u); // the conversation ended: back on the system page
}

TEST(dialog_screen, the_other_choice_ends_without_effects) {
    fixture f;
    f.s.screens().push(f.chart());
    pick(f.s.screens().top(), f.systems[1]);
    f.s.tap("key:return");
    f.s.tap("key:return");
    f.s.tap("key:down");
    f.s.tap("key:return"); // GOODBYE
    EXPECT_EQ(f.s.screens().size(), 2u);
    const auto player = *f.world.view<player_tag>().begin();
    EXPECT_EQ(f.world.get<variables>(player).get("friends"), 0);
}

TEST(session, tap_presses_for_exactly_one_tick) {
    fixture f;
    f.s.screens().push(f.chart());
    f.s.tap("key:.");
    f.s.tick(); // no key held: nothing moves
    f.s.tick();
    auto* map = dynamic_cast<screens::starmap_screen*>(f.s.screens().top());
    EXPECT_TRUE(map->selected() == f.systems[2]);
}

// ------------------------------------------------------------------- trade

namespace {

trade::price_row sample_prices() {
    trade::price_row r;
    r.sells[0] = 3, r.sells[5] = 2, r.sells[trade::fuel_item] = 1, r.sells[20] = 2;
    r.buys[1] = 2, r.buys[17] = 1, r.buys[19] = 3;
    return r;
}

struct trade_fixture {
    content::string_table strings;
    trade::ship_cargo cargo;
    session s{make_font(), ui::default_bindings()};
    std::vector<trade::deal> deals;
    trade_fixture() {
        for (int i = 0; i < trade::item_count; ++i)
            strings.set("item.name." + std::to_string(i), "ITEM " + std::to_string(i));
        cargo.goods.components[17] = 10;
        cargo.goods.components[1] = 2;
        cargo.goods.resources[0] = 4;
        cargo.fuel = 100;
        s.screens().push(std::make_unique<screens::trade_screen>(
            strings, "FEL", sample_prices(), cargo,
            [this](const trade::deal& d) { deals.push_back(d); }));
    }
    screens::trade_screen& screen() {
        return *dynamic_cast<screens::trade_screen*>(s.screens().top());
    }
};

} // namespace

TEST(trade_screen, lists_what_can_be_traded_and_puts_items_on_the_table) {
    trade_fixture f;
    f.s.tap("key:return"); // left list, first item the species buys and the player has: item 1
    EXPECT_EQ(f.screen().session().offered(trade::category::components), (std::vector<int>{1}));
    f.s.tap("key:down");
    f.s.tap("key:return"); // item 17
    EXPECT_EQ(f.screen().session().offered(trade::category::components), (std::vector<int>{1, 17}));
    f.s.tap("key:right");
    f.s.tap("key:return"); // the right list starts with item 0
    EXPECT_EQ(f.screen().session().requested(trade::category::components), (std::vector<int>{0}));
    EXPECT_EQ(f.screen().session().offered_value(trade::category::components), 3);
}

TEST(trade_screen, a_settled_deal_updates_the_cargo) {
    trade_fixture f;
    f.s.tap("key:right");
    f.s.tap("key:return"); // request item 0 (costs 3)
    f.s.tap("key:left");
    for (int i = 0; i < 3; ++i) { // offer item 1 (pays 2), then two casings (1 each)
        f.s.tap("key:return");
        if (i == 0)
            f.s.tap("key:down");
    }
    f.s.tap("key:a");
    ASSERT_EQ(f.deals.size(), 1u);
    EXPECT_TRUE(f.deals[0].accepted);
    EXPECT_EQ(f.cargo.goods.components[0], 1);
    EXPECT_EQ(f.cargo.goods.components[1], 1);
    EXPECT_EQ(f.cargo.goods.components[17], 8);
    EXPECT_EQ(f.cargo.fuel, 100);
}

TEST(trade_screen, a_deal_that_is_not_worth_it_is_refused) {
    trade_fixture f;
    f.s.tap("key:right");
    f.s.tap("key:return"); // request item 0 (3) with nothing offered
    f.s.tap("key:a");
    EXPECT_TRUE(f.deals.empty());
    EXPECT_EQ(f.cargo.goods.components[0], 0);
    f.s.tap("key:c"); // clearing the table empties it
    EXPECT_TRUE(f.screen().session().requested(trade::category::components).empty());
}

TEST(trade_screen, tab_switches_to_resources_and_fuel_can_be_bought) {
    trade_fixture f;
    f.s.tap("key:tab");
    f.s.tap("key:return"); // offer resource 19 (pays 3)
    f.s.tap("key:right");
    f.s.tap("key:return"); // request resource 20 (costs 2)
    f.s.tap("key:a");
    ASSERT_EQ(f.deals.size(), 1u);
    EXPECT_EQ(f.cargo.goods.resources[0], 3);
    EXPECT_EQ(f.cargo.goods.resources[1], 1);

    f.s.tap("key:tab"); // back to components: fuel is the last thing on the right
    f.s.tap("key:right");
    for (int i = 0; i < 6; ++i)
        f.s.tap("key:down"); // down to fuel
    f.s.tap("key:return");
    f.s.tap("key:left");
    f.s.tap("key:return"); // offer item 1 (pays 2, costs 1)
    f.s.tap("key:a");
    ASSERT_EQ(f.deals.size(), 2u);
    EXPECT_TRUE(f.deals[1].refilled_fuel);
    EXPECT_EQ(f.cargo.fuel, trade::full_fuel);
}

TEST(trade_screen, escape_leaves_without_committing_the_table) {
    trade_fixture f;
    f.s.tap("key:return"); // an offer on the table
    f.s.tap("key:escape");
    EXPECT_TRUE(f.s.screens().empty());
    EXPECT_EQ(f.cargo.goods.components[1], 2);
}

TEST(trade_screen, draws_without_trouble) {
    trade_fixture f;
    f.s.tap("key:return");
    const auto& frame = f.s.draw();
    EXPECT_TRUE(frame.valid());
}

TEST(system_screen, offers_trade_with_a_species_that_trades) {
    fixture f;
    f.s.screens().push(
        std::make_unique<screens::starmap_screen>(f.env(), f.systems, [&f](entt::entity e) {
            return std::make_unique<screens::system_screen>(
                f.env(), e, nullptr, [](int species) -> std::unique_ptr<ui::screen> {
                    if (species != 5)
                        return nullptr;
                    static content::string_table strings;
                    static trade::ship_cargo cargo;
                    return std::make_unique<screens::trade_screen>(strings, "FEL", sample_prices(),
                                                                   cargo);
                });
        }));
    pick(f.s.screens().top(), f.systems[1]); // EAST: species 5
    f.s.tap("key:return");
    ASSERT_EQ(f.s.screens().size(), 2u);
    f.s.tap("key:return"); // the cursor starts on TRADE
    EXPECT_EQ(f.s.screens().size(), 3u);
}

TEST(starmap, select_puts_the_cursor_on_a_system) {
    fixture f;
    f.s.screens().push(f.chart());
    auto* map = dynamic_cast<screens::starmap_screen*>(f.s.screens().top());
    EXPECT_TRUE(map->select(f.systems[3]));
    EXPECT_TRUE(map->selected() == f.systems[3]);
    EXPECT_FALSE(map->select(entt::null));
}

// ------------------------------------------------------------ conversation screen

namespace {

std::shared_ptr<const formats::dialog_bin> make_bin() {
    // Pool: "Hello,\rwanderer.", "ASK", "TRADE", "LEAVE", "Reply."
    const std::string pool = std::string("Hello,\rwanderer.\0", 17) + std::string("ASK\0", 4) +
                             std::string("TRADE\0", 6) + std::string("LEAVE\0", 6) +
                             std::string("Reply.\0", 7);
    auto put = [](std::vector<std::uint8_t>& f, int v) {
        f.push_back(static_cast<std::uint8_t>(v)), f.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    std::vector<std::uint8_t> f;
    put(f, 2);
    auto node = [&](std::vector<int> left, std::vector<int> right, int prose) {
        const int lc = static_cast<int>(left.size()), rc = static_cast<int>(right.size());
        left.resize(6, 0xFFFF), right.resize(2, 0xFFFF);
        for (int w : left)
            put(f, w);
        for (int w : right)
            put(f, w);
        put(f, prose), put(f, lc), put(f, rc);
    };
    node({17, 21}, {27}, 0); // node 0: ASK, TRADE, LEAVE
    node({}, {27}, 33);      // node 1: LEAVE, says "Reply."
    put(f, static_cast<int>(pool.size() - 1));
    f.insert(f.end(), pool.begin(), pool.end());
    auto bin = formats::parse_dialog_bin(f);
    EXPECT_TRUE(bin) << (bin ? "" : bin.error().message);
    return std::make_shared<const formats::dialog_bin>(*bin);
}

std::shared_ptr<const dialog::conversation> make_conversation() {
    auto c = dialog::parse_conversation(nlohmann::json::parse(R"({
      "bin": "x.bin", "start": [ { "state": "menu" } ],
      "states": {
        "menu": { "node": 0, "remember": true, "choices": [ { "target": "reply", "effects": [ { "var": "asked", "add": 1 } ] },
                                                           { "target": "market" }, { "target": "$end" } ] },
        "reply": { "node": 1, "choices": [ { "target": "$previous" } ] },
        "market": { "actions": [ "open_market" ], "switch": [ { "target": "$previous" } ] } } })"));
    EXPECT_TRUE(c) << (c ? "" : c.error().message);
    return std::make_shared<const dialog::conversation>(*c);
}

struct marker_screen final : ui::screen {
    std::string_view name() const override { return "marker"; }
    explicit marker_screen(int id) : id(id) {}
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::none(); }
    void draw(ui::screen_context&) override {}
    int id;
};

} // namespace

TEST(conversation_screen, shows_the_nodes_text_and_options_and_follows_the_graph) {
    fixture f;
    std::map<std::string, std::int64_t> vars;
    f.s.screens().push(std::make_unique<screens::conversation_screen>(
        make_conversation(), make_bin(), vars, "WANDERER", nullptr));
    auto* screen = dynamic_cast<screens::conversation_screen*>(f.s.screens().top());
    ASSERT_NE(screen, nullptr);
    EXPECT_EQ(screen->runner().current()->id, "menu");
    const auto before = f.s.draw().pixels;
    f.s.tap("key:return"); // ASK
    EXPECT_EQ(screen->runner().current()->id, "reply");
    EXPECT_EQ(vars["asked"], 1);
    EXPECT_NE(f.s.draw().pixels, before);
    f.s.tap("key:return"); // LEAVE is the only option: back to the remembered menu
    EXPECT_EQ(screen->runner().current()->id, "menu");
    f.s.tap("key:down");
    f.s.tap("key:down");
    f.s.tap("key:return"); // LEAVE: the conversation ends
    EXPECT_TRUE(f.s.screens().empty());
}

TEST(conversation_screen, an_action_can_open_another_screen) {
    fixture f;
    std::map<std::string, std::int64_t> vars;
    std::vector<std::string> seen;
    f.s.screens().push(std::make_unique<screens::conversation_screen>(
        make_conversation(), make_bin(), vars, "WANDERER",
        [&](const std::string& action,
            std::map<std::string, std::int64_t>&) -> std::unique_ptr<ui::screen> {
            seen.push_back(action);
            return std::make_unique<marker_screen>(7); // stands in for the trade table
        }));
    f.s.tap("key:down");
    f.s.tap("key:return"); // TRADE
    EXPECT_EQ(seen, std::vector<std::string>{"open_market"});
    ASSERT_EQ(f.s.screens().size(), 2u); // the new screen is on top
    auto* top = dynamic_cast<marker_screen*>(f.s.screens().top());
    ASSERT_NE(top, nullptr);
    EXPECT_EQ(top->id, 7);
}

namespace {
/// A screen that goes at its first update.
struct gone_at_once final : ui::screen {
    explicit gone_at_once(std::string name) : name_(std::move(name)) {}
    std::string_view name() const override { return name_; }
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::pop(); }
    void draw(ui::screen_context&) override {}
    std::string name_;
};

/// A talk whose opening asks for a page over it, and whose three lines each end it: asking for a
/// page over it, handing on a page of its own, or both.
std::shared_ptr<const dialog::conversation> make_ending_conversation() {
    auto c = dialog::parse_conversation(nlohmann::json::parse(R"({
      "bin": "x.bin", "on_start": ["over"], "start": [ { "state": "menu" } ],
      "states": {
        "menu": { "node": 0, "choices": [ { "target": "$end", "actions": ["over"] },
                                         { "target": "$end", "actions": ["page"] },
                                         { "target": "$end", "actions": ["over", "page"] } ] } } })"));
    EXPECT_TRUE(c) << (c ? "" : c.error().message);
    return std::make_shared<const dialog::conversation>(*c);
}

/// That talk on a session, with what it asks for counted.
struct ending_talk {
    fixture f;
    std::map<std::string, std::int64_t> vars;
    int overs_waiting = 0, afters = 0;
    std::vector<std::string> ended_in;
    ending_talk() {
        auto talk = std::make_unique<screens::conversation_screen>(
            make_ending_conversation(), make_bin(), vars, "WANDERER",
            [this](const std::string& action,
                   std::map<std::string, std::int64_t>&) -> std::unique_ptr<ui::screen> {
                if (action == "over")
                    ++overs_waiting;
                return action == "page" ? std::make_unique<gone_at_once>("page") : nullptr;
            });
        talk->set_pages_over([this]() -> std::unique_ptr<ui::screen> {
            if (overs_waiting == 0)
                return nullptr;
            --overs_waiting;
            return std::make_unique<gone_at_once>("over");
        });
        talk->set_after([this]() -> std::unique_ptr<ui::screen> {
            ++afters;
            return nullptr;
        });
        talk->set_ends_in_page([this](std::unique_ptr<ui::screen> page) {
            ended_in.emplace_back(page->name());
            return std::make_unique<gone_at_once>("before the page");
        });
        f.s.screens().push(std::make_unique<gone_at_once>("under"));
        // (The screen under stays: it goes only when updated, and it is not on top.)
        f.s.screens().push(std::move(talk));
    }
    std::vector<std::string> names() { return f.s.screens().names(); }
};
} // namespace

TEST(conversation_screen, a_page_over_it_comes_as_it_opens_and_with_its_last_choice_it_goes_on) {
    ending_talk t;
    t.f.s.tick();
    EXPECT_EQ(t.names(), (std::vector<std::string>{"under", "talk", "over"}))
        << "what its opening asked for, as it opens";
    t.f.s.tick();
    EXPECT_EQ(t.names(), (std::vector<std::string>{"under", "talk"}));
    t.f.s.tap("key:return"); // (the line that asks for a page over the talk, and ends it)
    EXPECT_EQ(t.names(), (std::vector<std::string>{"under", "talk", "over"}));
    EXPECT_EQ(t.afters, 0) << "the talk has not ended yet";
    t.f.s.tick(); // (the page goes)
    t.f.s.tick(); // (and the talk ends, into what follows it)
    EXPECT_EQ(t.afters, 1);
    EXPECT_EQ(t.names(), std::vector<std::string>{"under"});
}

TEST(conversation_screen,
     a_state_that_ends_the_talk_opens_its_page_from_a_choice_and_as_the_talk_opens) {
    for (const bool at_once : {false, true}) {
        SCOPED_TRACE(at_once);
        auto c = dialog::parse_conversation(
            nlohmann::json::parse(std::string(R"({ "bin": "x.bin", "start": [ { "state": ")") +
                                  (at_once ? "sold" : "menu") + R"(" } ],
              "states": { "menu": { "node": 0, "choices": [ { "target": "sold" } ] },
                          "sold": { "end": true, "on_enter": [ { "var": "sold", "add": 1 } ],
                                    "actions": ["page"] } } })"));
        ASSERT_TRUE(c) << c.error().message;
        fixture f;
        std::map<std::string, std::int64_t> vars;
        int pages = 0, ends = 0;
        auto talk = std::make_unique<screens::conversation_screen>(
            std::make_shared<const dialog::conversation>(*c), make_bin(), vars, "WANDERER",
            [&](const std::string&,
                std::map<std::string, std::int64_t>&) -> std::unique_ptr<ui::screen> {
                return std::make_unique<marker_screen>(++pages);
            });
        talk->set_ended([&] { ++ends; });
        f.s.screens().push(std::move(talk));
        EXPECT_EQ(pages, at_once ? 1 : 0);
        f.s.tap("key:return");
        EXPECT_EQ(f.s.screens().names(), std::vector<std::string>{"marker"})
            << "the page is in the talk's place";
        EXPECT_EQ(pages, 1);
        EXPECT_EQ(ends, 1);
        EXPECT_EQ(vars["sold"], 1);
    }
}

TEST(conversation_screen, a_talk_that_ends_in_a_page_of_its_own_has_it_put_in_place_as_asked) {
    for (const bool also_over : {false, true}) {
        SCOPED_TRACE(also_over);
        ending_talk t;
        t.f.s.tick();
        t.f.s.tick(); // (past the opening's page)
        t.f.s.tap("key:down");
        if (also_over)
            t.f.s.tap("key:down");
        t.f.s.tap("key:return");
        if (also_over) {
            EXPECT_EQ(t.names(), (std::vector<std::string>{"under", "talk", "over"}))
                << "the page over the talk first";
            EXPECT_TRUE(t.ended_in.empty());
            t.f.s.tick();
            t.f.s.tick();
        }
        EXPECT_EQ(t.ended_in, std::vector<std::string>{"page"});
        EXPECT_EQ(t.names(), (std::vector<std::string>{"under", "before the page"}));
        EXPECT_EQ(t.afters, 0) << "a talk that ends in a page asks for nothing after it";
    }
}

namespace {
/// A talk with a list line of its own, a button, an inserted word, a figure, and words that are
/// only read.
struct told_talk {
    std::shared_ptr<const formats::dialog_bin> bin;
    std::shared_ptr<const dialog::conversation> talk;
    told_talk() {
        // The pool's texts, by number: the greeting, ASK, BYE, ONE, "Read on."
        const std::vector<std::string> texts{"Hi %s,\ryou have [@].", "ASK", "BYE", "ONE",
                                             "Read on."};
        std::string pool;
        std::vector<int> at;
        for (const auto& text : texts)
            at.push_back(static_cast<int>(pool.size())), pool += text + '\0';
        std::vector<std::uint8_t> f;
        const auto put = [&](int v) {
            f.push_back(static_cast<std::uint8_t>(v)),
                f.push_back(static_cast<std::uint8_t>(v >> 8));
        };
        const auto node = [&](std::vector<int> left, std::vector<int> right, int prose) {
            const int lc = static_cast<int>(left.size()), rc = static_cast<int>(right.size());
            left.resize(6, 0xFFFF), right.resize(2, 0xFFFF);
            for (int w : left)
                put(w);
            for (int w : right)
                put(w);
            put(prose), put(lc), put(rc);
        };
        put(2);
        node({at[1]}, {at[2]}, at[0]);
        node({}, {at[1]}, at[4]);
        put(static_cast<int>(pool.size() - 1));
        f.insert(f.end(), pool.begin(), pool.end());
        bin = std::make_shared<const formats::dialog_bin>(formats::parse_dialog_bin(f).value());
        talk = std::make_shared<const dialog::conversation>(
            dialog::parse_conversation(nlohmann::json::parse(R"({
          "bin": "x.bin", "start": [ { "state": "menu" } ],
          "states": {
            "menu": { "node": 0, "figures": [ "count" ],
                      "list": [ { "text": 3, "target": "read", "actions": [ "noted:one" ] } ],
                      "choices": [ { "target": "$end" } ] },
            "read": { "node": 1, "continue": "menu" } } })"))
                .value());
    }
};
} // namespace

TEST(conversation_screen, tells_what_it_shows_and_what_is_chosen_in_order) {
    using screen = screens::conversation_screen;
    const told_talk t;
    for (const bool listening : {true, false}) {
        fixture f;
        std::map<std::string, std::int64_t> vars{{"count", 7}};
        std::vector<std::string> told;
        auto made = std::make_unique<screen>(
            t.talk, t.bin, vars, "WANDERER",
            [&](const std::string& action,
                std::map<std::string, std::int64_t>&) -> std::unique_ptr<ui::screen> {
                told.push_back("action " + action);
                return nullptr;
            });
        made->set_observer({[&] { return listening; }, [&] { return listening; },
                            [&](screen::shown_words w) {
                                std::string line = "said " + w.state + " " +
                                                   std::to_string(w.node) + " '" + w.text + "'";
                                for (const auto& word : w.words)
                                    line += " [" + word + "]";
                                told.push_back(line);
                            },
                            [&](screen::taken_choice c) {
                                told.push_back("chose " + c.state + " " + std::to_string(c.option) +
                                               " " + std::to_string(c.text_id) + " '" + c.text +
                                               "'");
                            }});
        // (The word is set after the screen is made, as the game sets it: the first words have it
        // all the same.)
        made->set_insert([](int) { return std::string("friend"); });
        f.s.screens().push(std::move(made));
        EXPECT_TRUE(told.empty());
        f.s.tick();
        f.s.tick();
        f.s.tap("key:return"); // the list's line
        f.s.tap("key:return"); // words only read
        f.s.tap("key:down");
        f.s.tap("key:return"); // BYE
        EXPECT_TRUE(f.s.screens().empty());
        EXPECT_EQ(vars, (std::map<std::string, std::int64_t>{{"count", 7}}));
        if (listening)
            EXPECT_EQ(told, (std::vector<std::string>{
                                "said menu 0 'Hi friend, you have [7].' [friend] [7]",
                                "chose menu 0 3 'ONE'",
                                "action noted:one",
                                "said read 1 'Read on.'",
                                "chose read 0 1 'ASK'",
                                "said menu 0 'Hi friend, you have [7].' [friend] [7]",
                                "chose menu 1 2 'BYE'",
                            }));
        else
            EXPECT_EQ(told, std::vector<std::string>{"action noted:one"});
    }
}

// ------------------------------------------------------------ mining

TEST(conversation_screen, asks_for_a_nodes_word_once_however_often_it_draws) {
    const told_talk fixture;
    session s(make_font(), ui::default_bindings());
    std::map<std::string, std::int64_t> vars;
    auto made = std::make_unique<screens::conversation_screen>(fixture.talk, fixture.bin, vars,
                                                               "FEL", nullptr);
    std::vector<int> asked;
    made->set_insert([&](int node) {
        asked.push_back(node);
        return std::string("you");
    });
    s.screens().push(std::move(made));
    for (int i = 0; i < 5; ++i) {
        s.tick();
        s.draw();
    }
    EXPECT_EQ(asked, std::vector<int>{0});
}

namespace {
/// A talk whose first state is said by another and goes on by itself after 20 ticks, to one of
/// twenty answers a script gives.
struct going_talk {
    const told_talk words;
    std::shared_ptr<const dialog::conversation> talk = std::make_shared<const dialog::conversation>(
        dialog::parse_conversation(nlohmann::json::parse(R"({
              "bin": "x.bin", "start": [{"state": "aside"}],
              "speakers": {"captain": "{who}"}, "inserts": {"who": "name", "n": "count"},
              "states": {
                "aside": {"node": 1, "speaker": "captain", "goes_on": 20, "continue": "menu"},
                "menu": {"node": 0, "list": [{"from": "mod.p.things", "target": "$end"}],
                         "choices": [{"target": "$end"}]}}})"))
            .value());
    std::map<std::string, std::int64_t> vars{{"count", 1000}};
    text_map texts;
    session s{make_font(), ui::default_bindings()};
    screens::conversation_screen* page = nullptr;
    going_talk() {
        texts["name"] = "Ash";
        auto made = std::make_unique<screens::conversation_screen>(
            talk, words.bin, vars, "FEL", nullptr, &texts,
            [](const std::string&, const std::string&) {
                std::vector<dialog::given_answer> out;
                for (int i = 0; i < 20; ++i)
                    out.push_back({"Take {n} of " + std::to_string(i), {}});
                return out;
            });
        page = made.get();
        s.screens().push(std::move(made));
    }
    std::string state() const { return page->runner().current()->id; }
};
} // namespace

TEST(conversation_screen, a_state_goes_on_by_itself_after_its_time_or_at_a_key) {
    going_talk waits;
    waits.s.tick();
    EXPECT_EQ(waits.state(), "aside");
    EXPECT_EQ(waits.page->speaker_now(), "Ash") << "the name its speaker is given";
    for (int i = 0; i < 15; ++i)
        waits.s.tick();
    EXPECT_EQ(waits.state(), "aside");
    for (int i = 0; i < 10; ++i)
        waits.s.tick();
    EXPECT_EQ(waits.state(), "menu");
    EXPECT_EQ(waits.page->speaker_now(), "FEL");

    going_talk pressed;
    pressed.s.tick();
    pressed.s.tap("key:return");
    EXPECT_EQ(pressed.state(), "menu");

    going_talk held;
    held.page->hold_still();
    for (int i = 0; i < 60; ++i)
        held.s.tick();
    EXPECT_EQ(held.state(), "aside");
}

TEST(conversation_screen, shows_every_answer_a_script_gives_on_a_page_with_no_places_for_them) {
    going_talk t;
    t.page->jump("menu");
    t.s.tick();
    const auto offers = t.page->offers();
    ASSERT_EQ(offers.size(), 21u); // (and the button)
    EXPECT_EQ(offers[19], "Take 1000 of 19");
    t.s.draw();
}

TEST(conversation_screen, asks_a_script_again_with_what_a_page_over_the_talk_changed) {
    // (The page is a trade, say: the ship's stock is what it changes, and the variables hold it
    // only as the talk reads the ship.)
    struct trade_page final : ui::screen {
        int& stock;
        explicit trade_page(int& s) : stock(s) {}
        ui::screen_action update(ui::screen_context&) override {
            stock = 3;
            return ui::screen_action::pop();
        }
        void draw(ui::screen_context&) override {}
        std::string_view name() const override { return "trade"; }
    };
    const told_talk words;
    const auto talk = std::make_shared<const dialog::conversation>(
        dialog::parse_conversation(nlohmann::json::parse(R"({
          "bin": "x.bin", "start": [{"state": "menu"}], "inserts": {"n": "stock"},
          "states": {"menu": {"node": 0,
            "list": [{"from": "mod.p.sell", "target": "menu", "actions": ["trade"]},
                     {"from": "mod.p.more", "target": "$end"}],
            "choices": [{"target": "$end"}]}}})"))
            .value());
    int stock = 8, depth = 0;
    std::map<std::string, std::int64_t> vars{{"stock", 8}};
    session s(make_font(), ui::default_bindings());
    auto made = std::make_unique<screens::conversation_screen>(
        talk, words.bin, vars, "FEL",
        [&](const std::string&, std::map<std::string, std::int64_t>&) {
            return std::make_unique<trade_page>(stock);
        },
        nullptr,
        [&](const std::string& from, const std::string&) {
            dialog::given_answer one;
            one.text = from + " " + std::to_string(vars["stock"]) + " of {n}";
            return std::vector<dialog::given_answer>{one};
        });
    made->set_sync([&](bool after) {
        depth += after ? -1 : 1;
        if (!after)
            vars["stock"] = stock;
        else
            stock = static_cast<int>(vars["stock"]);
    });
    auto* const page = made.get();
    s.screens().push(std::move(made));
    s.tick();
    EXPECT_EQ(page->offers()[0], "mod.p.sell 8 of 8");
    s.tap("key:return");
    for (int i = 0; i < 3; ++i)
        s.tick();
    EXPECT_EQ(stock, 3) << "what the page did stays done";
    EXPECT_EQ(page->offers()[0], "mod.p.sell 3 of 3");
    EXPECT_EQ(page->offers()[1], "mod.p.more 3 of 3");
    EXPECT_EQ(depth, 0) << "the ship is handed back as often as it is taken";
}

TEST(system_screen, mines_deposits_one_at_a_time_until_the_pods_run_out) {
    fixture f;
    auto& deposits = f.world.get<system_deposits>(f.systems[0]);
    deposits.slots[1] = 2;
    deposits.slots[4] = 0;
    deposits.slots[6] = 3;
    deposits.slots[8] = 1;
    f.s.screens().push(std::make_unique<screens::system_screen>(
        f.env(), f.systems[0], [](int) { return std::unique_ptr<ui::screen>(); }));
    const auto player = *f.world.view<player_tag>().begin();
    // Nobody to talk to or trade with here, so the cursor starts on MINE.
    f.s.tap("key:return");
    f.s.tap("key:return");
    f.s.tap("key:return");
    EXPECT_EQ(f.world.get<survey::mining_hold>(player).pods, 0);
    EXPECT_EQ(deposits.slots[1], 0x12);
    EXPECT_EQ(deposits.slots[4], 0x10);
    EXPECT_EQ(deposits.slots[6], 0x13);
    EXPECT_EQ(deposits.slots[8], 1); // no pod left for this one
    EXPECT_EQ(f.world.get<survey::mining_hold>(player).stock[2], 1);
    f.s.tap("key:return");
    EXPECT_EQ(deposits.slots[8], 1);
}

// A game that does not let a screen be saved at gives its dialog no way to open a save there; the
// key then says why, on the chart's bar and on a system's page, instead of doing nothing.
TEST(file_keys, a_save_key_where_no_dialog_opens_puts_the_refusal_line_up) {
    fixture f;
    const auto refuse =
        [](bool saving, std::string_view, entt::entity,
           std::shared_ptr<std::unique_ptr<ui::screen>>) -> std::unique_ptr<ui::screen> {
        EXPECT_TRUE(saving);
        return nullptr;
    };
    auto chart = f.chart();
    auto* map = dynamic_cast<screens::starmap_screen*>(chart.get());
    ASSERT_NE(map, nullptr);
    map->set_file_dialog(refuse, "NOT HERE");
    f.s.screens().push(std::move(chart));
    f.s.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
    f.s.tap("key:g");
    f.s.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
    EXPECT_EQ(map->status(), "NOT HERE");

    auto page = std::make_unique<screens::system_screen>(
        f.env(), f.systems[0], [](int) { return std::unique_ptr<ui::screen>(); });
    auto* const shown = page.get();
    shown->set_file_dialog(refuse, "NOT HERE");
    f.s.screens().push(std::move(page));
    EXPECT_TRUE(shown->message().empty());
    f.s.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
    f.s.tap("key:g");
    f.s.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
    EXPECT_EQ(shown->message(), "NOT HERE");
}

// A conversation that ends in hostilities is answered on the page's first tick: a save key pressed
// in that same tick waits (it would keep a page whose attack is still to come).
TEST(system_screen, the_attack_after_a_conversation_comes_before_a_save_key_of_the_same_tick) {
    fixture f;
    auto fight = [](int, entt::entity) -> std::unique_ptr<ui::screen> {
        return std::make_unique<marker_screen>(1);
    };
    auto angry = nlohmann::json::parse(R"({
      "start": "hello",
      "nodes": {
        "hello": { "text": "hello", "choices": [
          { "text": "opt.peace", "target": "reply", "effects": [ { "var": "hostile", "set": 2 } ] } ] },
        "reply": { "text": "reply" } } })");
    auto graph = dialog::parse_graph(angry);
    ASSERT_TRUE(graph);
    const auto player = *f.world.view<player_tag>().begin();
    auto page = std::make_unique<screens::system_screen>(
        f.env(), f.systems[1],
        [&](int) -> std::unique_ptr<ui::screen> {
            return std::make_unique<screens::dialog_screen>(
                std::make_shared<const dialog::graph>(*graph),
                f.world.get<variables>(player).values, f.strings, "FEL");
        },
        nullptr, nullptr, nullptr, fight);
    page->set_file_dialog(
        [](bool, std::string_view, entt::entity,
           std::shared_ptr<std::unique_ptr<ui::screen>>) -> std::unique_ptr<ui::screen> {
            return std::make_unique<marker_screen>(2);
        });
    f.s.screens().push(std::move(page));
    f.s.tap("key:return"); // TALK
    ASSERT_EQ(f.s.screens().size(), 2u);
    f.s.tap("key:return"); // the answer
    f.s.tap("key:return"); // CONTINUE: the conversation ends, back on the page
    ASSERT_EQ(f.s.screens().size(), 1u);
    // The page's first tick since: Alt with G, and the attack.
    f.s.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
    f.s.tap("key:g");
    f.s.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
    ASSERT_EQ(f.s.screens().size(), 2u);
    const auto* top = dynamic_cast<marker_screen*>(f.s.screens().top());
    ASSERT_NE(top, nullptr);
    EXPECT_EQ(top->id, 1) << "the fight, not the save dialog";
}

TEST(system_screen, cannot_mine_a_system_the_ship_is_not_at) {
    fixture f;
    f.world.get<system_deposits>(f.systems[1]).slots[0] = 1;
    f.s.screens().push(std::make_unique<screens::system_screen>(
        f.env(), f.systems[1], [](int) { return std::unique_ptr<ui::screen>(); }));
    f.s.tap("key:return"); // the cursor starts on LEAVE
    EXPECT_TRUE(f.s.screens().empty());
    EXPECT_EQ(f.world.get<system_deposits>(f.systems[1]).slots[0], 1);
}

// ------------------------------------------------------------------- intro

namespace {
std::shared_ptr<const content::image> solid_picture(std::uint8_t colour) {
    auto img = std::make_shared<content::image>();
    img->width = 320, img->height = 200;
    img->pixels.assign(320 * 200, colour);
    return img;
}
} // namespace

TEST(intro_screen, pictures_dissolve_in_one_after_another_and_hold_between) {
    session s{make_font(), ui::default_bindings()};
    s.screens().push(std::make_unique<screens::intro_screen>(
        std::vector{solid_picture(5), solid_picture(9)}));
    auto* intro = dynamic_cast<screens::intro_screen*>(s.screens().top());
    ASSERT_NE(intro, nullptr);
    const auto count = [&](std::uint8_t colour) {
        return std::ranges::count(intro->shown().pixels, colour);
    };
    // 0x1C9 pixels a tick, in a scattered order, the whole picture in 141 ticks.
    s.tick();
    EXPECT_EQ(count(5), screens::intro_screen::pixels_per_frame);
    for (int i = 1; i < 141; ++i)
        s.tick();
    EXPECT_EQ(count(5), 320 * 200);
    EXPECT_TRUE(intro->holding());
    // The hold: 100 ticks of the game's clock, which misses one simulation tick in seven.
    int held = 0;
    while (intro->holding() && held < 200) {
        s.tick();
        ++held;
    }
    EXPECT_GE(held, 116);
    EXPECT_LE(held, 118);
    EXPECT_FALSE(intro->holding());
    s.tick(); // (the next picture starts coming in with the tick after the hold)
    EXPECT_EQ(count(9), screens::intro_screen::pixels_per_frame);
}

TEST(intro_screen, a_key_cuts_a_hold_short_and_the_end_pops_the_screen) {
    session s{make_font(), ui::default_bindings()};
    s.screens().push(std::make_unique<screens::title_screen>("T", std::vector<screens::title_screen::entry>{}));
    s.screens().push(std::make_unique<screens::intro_screen>(std::vector{solid_picture(5)}));
    auto* intro = dynamic_cast<screens::intro_screen*>(s.screens().top());
    ASSERT_NE(intro, nullptr);
    for (int i = 0; i < 141; ++i)
        s.tick();
    ASSERT_TRUE(intro->holding());
    s.tap("key:space");
    EXPECT_FALSE(intro->holding()); // the dissolve to black began at once (the key came in a tick)
    for (int i = 0; i < 145 && s.screens().top() == intro; ++i)
        s.tick();
    EXPECT_NE(s.screens().top(), intro); // popped: the title is on top again
}

TEST(slide_screen, each_picture_comes_a_frame_after_its_colours_and_the_show_ends_after_the_last_hold) {
    session s{make_font(), ui::default_bindings()};
    s.screens().push(std::make_unique<screens::title_screen>("T", std::vector<screens::title_screen::entry>{}));
    const auto a = solid_picture(1), b = solid_picture(2), c = solid_picture(3);
    s.screens().push(std::make_unique<screens::slide_screen>(std::vector{a, b, c}));
    auto* show = dynamic_cast<screens::slide_screen*>(s.screens().top());
    ASSERT_NE(show, nullptr);
    const auto tick_to = [&](int n) {
        for (int i = 0; i < n; ++i)
            s.tick();
    };
    EXPECT_EQ(&show->shown(), a.get());
    tick_to(130);
    EXPECT_EQ(&show->colours(), b.get()); // the second picture's colours, on the first picture
    EXPECT_EQ(&show->shown(), a.get());
    tick_to(1);
    EXPECT_EQ(&show->shown(), b.get());
    tick_to(120);
    EXPECT_EQ(&show->colours(), c.get());
    EXPECT_EQ(&show->shown(), b.get());
    tick_to(1);
    EXPECT_EQ(&show->shown(), c.get());
    EXPECT_FALSE(show->finished());
    tick_to(119);
    ASSERT_EQ(s.screens().top(), show);
    EXPECT_FALSE(show->finished());
    tick_to(1);
    EXPECT_NE(s.screens().top(), show); // finished, and popped: it is gone
}

TEST(slide_screen, a_key_ends_the_show) {
    session s{make_font(), ui::default_bindings()};
    s.screens().push(std::make_unique<screens::title_screen>("T", std::vector<screens::title_screen::entry>{}));
    s.screens().push(std::make_unique<screens::slide_screen>(std::vector{solid_picture(1), solid_picture(2)}));
    auto* show = dynamic_cast<screens::slide_screen*>(s.screens().top());
    s.tick();
    s.tap("key:space");
    EXPECT_NE(s.screens().top(), show);
}

TEST(animation_screen, steps_land_on_every_second_tick_of_the_pc_clock_and_the_end_of_the_script_ends_it) {
    // A picture and a script that waits three calls and ends.
    formats::pan_file pan;
    pan.max_x = 3, pan.max_y = 3;
    content::image bg;
    bg.width = bg.height = 4;
    bg.pixels.assign(16, 1);
    pan.background = bg;
    pan.control = {0x05, 0x00, 0x03, 0x00, 0x02, 0x15};
    session s{make_font(), ui::default_bindings()};
    s.screens().push(std::make_unique<screens::title_screen>("T", std::vector<screens::title_screen::entry>{}));
    s.screens().push(std::make_unique<screens::animation_screen>(std::make_shared<const formats::pan_file>(pan)));
    auto* show = dynamic_cast<screens::animation_screen*>(s.screens().top());
    ASSERT_NE(show, nullptr);
    EXPECT_EQ(show->steps(), 1);
    // (A tick of the PC's clock is 3.84 ticks of the game's: the clock reaches 1 at tick 4, 3 at
    // tick 12, 5 at tick 20.)
    const auto tick_to = [&](int n) {
        for (int i = 0; i < n; ++i)
            s.tick();
    };
    tick_to(3);
    EXPECT_EQ(show->steps(), 1);
    tick_to(1);
    EXPECT_EQ(show->steps(), 2);
    tick_to(7);
    EXPECT_EQ(show->steps(), 2);
    tick_to(1);
    EXPECT_EQ(show->steps(), 3);
    tick_to(7);
    ASSERT_EQ(s.screens().top(), show);
    EXPECT_FALSE(show->finished());
    tick_to(1);
    EXPECT_NE(s.screens().top(), show); // the script ended: the screen is popped, and gone
}

TEST(animation_screen, a_key_ends_it) {
    formats::pan_file pan;
    pan.max_x = 3, pan.max_y = 3;
    content::image bg;
    bg.width = bg.height = 4;
    bg.pixels.assign(16, 1);
    pan.background = bg;
    pan.control = {0x14}; // halt
    session s{make_font(), ui::default_bindings()};
    s.screens().push(std::make_unique<screens::title_screen>("T", std::vector<screens::title_screen::entry>{}));
    s.screens().push(std::make_unique<screens::animation_screen>(std::make_shared<const formats::pan_file>(pan)));
    auto* show = dynamic_cast<screens::animation_screen*>(s.screens().top());
    s.tick();
    s.tap("key:space");
    EXPECT_NE(s.screens().top(), show);
}

namespace {
struct counting_driver final : audio::sound_driver {
    int plays = 0, last = -1, stops = 0;
    void play(int e, int) override { ++plays; last = e; }
    void stop() override { ++stops; }
    void tick() override {}
};
} // namespace

TEST(session, alt_v_switches_the_sound_off_and_on) {
    fixture f;
    counting_driver d;
    const auto cues = audio::cue_map::parse(
        R"({"cues": {"effect.ui.confirm": {"sources": [{"driver": "any", "effect": 26}]}}})");
    ASSERT_TRUE(cues) << cues.error().message;
    audio::cue_player player(*cues, d);
    f.s.set_sound(&player);
    f.s.screens().push(f.chart());
    ASSERT_TRUE(f.s.sound_on());
    f.s.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
    f.s.tap("key:v");
    EXPECT_FALSE(f.s.sound_on());
    EXPECT_EQ(d.stops, 1);
    f.s.tap("key:v");
    EXPECT_TRUE(f.s.sound_on());
    EXPECT_EQ(d.last, 0x1A);
    // Without Alt, V does nothing to it.
    f.s.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
    f.s.tap("key:v");
    EXPECT_TRUE(f.s.sound_on());
}

namespace {

/// A screen that gives way to another at any key, as an opening does, or by itself.
class passing_screen final : public ui::screen {
public:
    explicit passing_screen(bool by_itself) : by_itself_(by_itself) {}
    std::string_view name() const override { return "passing"; }
    ui::screen_action update(ui::screen_context& ctx) override {
        if (!by_itself_ && !ctx.input.any_pressed())
            return ui::screen_action::none();
        return ui::screen_action::replace(std::make_unique<passing_screen>(false));
    }
    void draw(ui::screen_context&) override {}

private:
    bool by_itself_;
};

} // namespace

/// Alt-Q asks its question over a screen that any key would end, and when the screen changed by
/// itself after Alt went down.
TEST(session, alt_q_asks_over_a_screen_a_key_would_end) {
    for (const bool by_itself : {false, true}) {
        fixture f;
        f.s.set_quit_prompt([](bool holds_mouse) -> std::unique_ptr<ui::screen> {
            return std::make_unique<ui::quit_prompt>(holds_mouse);
        });
        f.s.screens().push(std::make_unique<passing_screen>(by_itself));
        auto* const first = f.s.screens().top();
        f.s.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
        f.s.tick();
        EXPECT_EQ(f.s.screens().top() != first, by_itself);
        f.s.tap("key:q");
        ASSERT_EQ(f.s.screens().top()->name(), "quit_prompt") << by_itself;
        f.s.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
        f.s.tick();
        f.s.tap("key:y");
        EXPECT_FALSE(f.s.tick());
        EXPECT_TRUE(f.s.screens().empty());
    }
}

namespace {

/// A screen with nothing on it.
class plain_screen final : public ui::screen {
public:
    std::string_view name() const override { return "plain"; }
    ui::screen_action update(ui::screen_context& ctx) override {
        return ctx.input.pressed("ui.select") ? ui::screen_action::pop()
                                              : ui::screen_action::none();
    }
    void draw(ui::screen_context&) override {}
};

/// A mod's page on a blank cockpit, driven as the program drives it.
struct shown_page {
    session s;
    combat::ship_systems ship;
    screens::mod_page_screen* page = nullptr;

    /// `drawing` (null: the original games' pictures) is as the session's.
    explicit shown_page(screens::page_source source, present::presentation* drawing = nullptr)
        : s(make_font(), ui::default_bindings(), {}, drawing) {
        screens::cockpit_menu_screen::assets a;
        auto picture = std::make_shared<content::image>();
        picture->width = 320, picture->height = 200;
        picture->pixels.assign(320 * 200, 0);
        a.cockpit.picture = picture;
        a.font = make_font();
        a.instruments.ship = &ship;
        auto made = std::make_unique<screens::mod_page_screen>(std::move(a), std::move(source));
        page = made.get();
        s.screens().push(std::make_unique<plain_screen>());
        s.screens().push(std::move(made));
        s.tick();
    }
    bool up() const { return s_top() == page; }
    ui::screen* s_top() const { return const_cast<session&>(s).screens().top(); }
    std::string row(std::size_t i) const {
        std::string out;
        for (const auto& piece : page->laid_out().at(i).pieces)
            out += (out.empty() ? "" : "|") + piece.words.text;
        return out;
    }
    /// A left click with the pointer at `x`, `y` (pixels of the picture).
    void click(int x, int y) {
        s.feed({input::input_event::kind::pointer, {}, false, x, y});
        s.tick();
        s.tap("mouse:left");
        s.tick();
    }
    /// One notch of the mouse's wheel: pressed and let go before the tick, as the platform gives
    /// it.
    void notch(const char* code) {
        s.feed({input::input_event::kind::button, code, true, 0, 0});
        s.feed({input::input_event::kind::button, code, false, 0, 0});
        s.tick();
    }
    /// Whether the picture has the colour of the arrow heads at `x`, `y`.
    bool white_at(int x, int y) {
        const auto& picture = s.draw();
        return picture.pixels.at(static_cast<std::size_t>(y * picture.width + x)) == 0x0F;
    }
};

/// A page of `count` short lines, of the kind given.
screens::page_content short_lines(screens::page_content::kind what, int count) {
    screens::page_content content;
    content.what = what;
    for (int i = 0; i < count; ++i)
        content.lines.push_back({"entry " + std::to_string(i), false, screens::page_colour::green});
    return content;
}

screens::page_source fixed_page(screens::page_content content) {
    screens::page_source source;
    source.name = "mod.m.page";
    source.show = [content] { return std::optional(content); };
    return source;
}

} // namespace

TEST(mod_page, wraps_words_to_the_view_and_scrolls_them) {
    screens::page_content content;
    content.title = "LOG";
    // (Each letter of the font takes five pixels, and the view 240: 48 letters a row.)
    content.lines.push_back(
        {std::string(30, 'a') + " " + std::string(30, 'b'), false, screens::page_colour::green});
    content.lines.push_back({std::string(100, 'c'), true, screens::page_colour::red});
    for (int i = 0; i < 12; ++i)
        content.lines.push_back({"line " + std::to_string(i), false, screens::page_colour::green});
    shown_page shown(fixed_page(content));
    ASSERT_TRUE(shown.up());
    EXPECT_EQ(shown.page->name(), "mod.m.page");
    EXPECT_EQ(shown.row(0), std::string(30, 'a') + " ");
    EXPECT_EQ(shown.row(1), std::string(30, 'b'));
    // A word wider than the view is broken within it, a bold one a pixel sooner.
    EXPECT_EQ(shown.row(2), std::string(47, 'c'));
    EXPECT_TRUE(shown.page->laid_out()[3].pieces[0].words.bold);
    ASSERT_EQ(shown.page->laid_out().size(), 17u);
    EXPECT_EQ(shown.page->first_row(), 0u);
    shown.s.tap("key:down"), shown.s.tick();
    EXPECT_EQ(shown.page->first_row(), 1u);
    shown.s.tap("key:pagedown"), shown.s.tick();
    EXPECT_EQ(shown.page->first_row(), 8u) << "the last row stays at the bottom";
    shown.s.tap("key:up"), shown.s.tick();
    EXPECT_EQ(shown.page->first_row(), 7u);
    shown.s.draw();
    shown.s.tap("key:escape");
    EXPECT_FALSE(shown.up());
    EXPECT_EQ(shown.s.screens().size(), 1u);
}

TEST(mod_page, takes_the_line_chosen_of_a_list_and_is_made_anew) {
    int shows = 0;
    std::vector<std::size_t> taken;
    screens::page_source source;
    source.show = [&] {
        screens::page_content content;
        content.what = screens::page_content::kind::list;
        ++shows;
        for (int i = 0; i < 20; ++i)
            content.lines.push_back(
                {"entry " + std::to_string(i), false, screens::page_colour::green});
        return std::optional(content);
    };
    source.choose = [&](std::size_t i) {
        taken.push_back(i);
        screens::page_answer answer;
        if (i == 12)
            answer.then = screens::page_answer::what::close;
        if (i == 2)
            answer = {screens::page_answer::what::open, std::make_unique<plain_screen>()};
        return answer;
    };
    shown_page shown(std::move(source));
    shown.s.tap("key:down"), shown.s.tick();
    EXPECT_EQ(shown.page->selected(), 1u);
    shown.s.tap("key:return"), shown.s.tick();
    EXPECT_EQ(taken, std::vector<std::size_t>{1});
    EXPECT_EQ(shows, 2);
    EXPECT_EQ(shown.page->selected(), 1u);
    // The pointer takes the line it is over (the third row, from 36 pixels down).
    shown.s.feed({input::input_event::kind::pointer, {}, false, 60, 20});
    shown.s.tick();
    shown.s.feed({input::input_event::kind::pointer, {}, false, 60, 40});
    shown.s.tick();
    EXPECT_EQ(shown.page->selected(), 2u);
    shown.s.tap("mouse:left");
    EXPECT_EQ(shown.s.screens().top()->name(), "plain");
    shown.s.tap("key:return"), shown.s.tick();
    ASSERT_TRUE(shown.up());
    EXPECT_EQ(shows, 3) << "made anew as the page over it is left";
    // The view follows the line chosen.
    shown.s.tap("key:pagedown"), shown.s.tick();
    EXPECT_EQ(shown.page->selected(), 11u);
    EXPECT_EQ(shown.page->first_row(), 3u);
    shown.s.tap("key:down"), shown.s.tick();
    shown.s.tap("key:return");
    EXPECT_EQ(taken.back(), 12u);
    EXPECT_FALSE(shown.up());
}

TEST(mod_page, lays_out_a_table_under_headings_that_stay_and_cuts_what_does_not_fit) {
    screens::page_content content;
    content.what = screens::page_content::kind::table;
    content.columns = {{"WHEN", 6}, {"WHERE", 12}};
    for (int i = 0; i < 12; ++i)
        content.rows.push_back({{std::to_string(i), false, screens::page_colour::green},
                                {"A VERY LONG NAME INDEED", false, screens::page_colour::yellow}});
    shown_page shown(fixed_page(content));
    ASSERT_EQ(shown.page->laid_out().size(), 12u);
    const auto& cells = shown.page->laid_out()[0].pieces;
    ASSERT_EQ(cells.size(), 2u);
    EXPECT_EQ(cells[1].x, 36);
    // (Eleven cells of room, 66 pixels: thirteen letters, two of them the mark.)
    EXPECT_EQ(cells[1].words.text, "A VERY LONG..");
    shown.s.tap("key:pagedown"), shown.s.tick();
    EXPECT_EQ(shown.page->first_row(), 4u) << "the headings take one of the rows";
    shown.s.draw();
}

TEST(mod_page, places_words_by_row_and_column) {
    screens::page_content content;
    content.what = screens::page_content::kind::free;
    content.cells = {{0, 0, {"TOP", false, screens::page_colour::white}},
                     {2, 10, {"THERE", true, screens::page_colour::blue}},
                     {2, 36, {"EDGES", false, screens::page_colour::grey}},
                     {1, 40, {"OUTSIDE", false, screens::page_colour::green}}};
    shown_page shown(fixed_page(content));
    ASSERT_EQ(shown.page->laid_out().size(), 3u);
    EXPECT_TRUE(shown.page->laid_out()[1].pieces.empty());
    EXPECT_EQ(shown.page->laid_out()[2].pieces[0].x, 60);
    EXPECT_EQ(shown.row(2), "THERE|ED..");
    shown.s.draw();
}

TEST(mod_page, closes_when_there_is_nothing_to_show) {
    screens::page_source source;
    source.show = [] { return std::optional<screens::page_content>(); };
    shown_page shown(std::move(source));
    EXPECT_EQ(shown.s.screens().size(), 1u);
}

// (The arrow heads stand at x 283, the one above on rows 19 to 21 and the one below on 91 to 93.)

TEST(mod_page, a_click_on_an_arrow_head_scrolls_a_page_of_words_a_row) {
    shown_page shown(fixed_page(short_lines(screens::page_content::kind::text, 20)));
    ASSERT_EQ(shown.page->laid_out().size(), 20u);
    EXPECT_FALSE(shown.white_at(283, 20)) << "nothing above";
    EXPECT_TRUE(shown.white_at(283, 92));
    shown.click(283, 92);
    ASSERT_TRUE(shown.up());
    EXPECT_EQ(shown.page->first_row(), 1u);
    EXPECT_TRUE(shown.white_at(283, 20));
    shown.click(283, 20);
    EXPECT_EQ(shown.page->first_row(), 0u);
    shown.click(283, 20);
    EXPECT_EQ(shown.page->first_row(), 0u) << "no head above, nothing to click";
    // The head can be hit a few pixels beside it.
    shown.click(279, 88);
    shown.click(287, 96);
    EXPECT_EQ(shown.page->first_row(), 2u);
    shown.click(283, 99);
    shown.click(276, 92);
    EXPECT_EQ(shown.page->first_row(), 2u) << "beside the head's place";
    for (int i = 0; i < 12; ++i)
        shown.click(283, 92);
    EXPECT_EQ(shown.page->first_row(), 11u) << "the last row stays at the bottom";
    EXPECT_FALSE(shown.white_at(283, 92)) << "nothing below";
    EXPECT_TRUE(shown.up());
    // The keys go on scrolling as before.
    shown.s.tap("key:up"), shown.s.tick();
    EXPECT_EQ(shown.page->first_row(), 10u);
}

TEST(mod_page, a_click_on_an_arrow_head_scrolls_a_list_without_taking_a_line) {
    std::vector<std::size_t> taken;
    auto source = fixed_page(short_lines(screens::page_content::kind::list, 20));
    source.choose = [&](std::size_t i) {
        taken.push_back(i);
        return screens::page_answer{};
    };
    shown_page shown(std::move(source));
    shown.click(283, 92);
    EXPECT_EQ(shown.page->first_row(), 1u);
    EXPECT_TRUE(taken.empty());
    EXPECT_EQ(shown.page->selected(), 1u) << "the line chosen stays on the page";
    shown.s.tap("key:down"), shown.s.tick();
    EXPECT_EQ(shown.page->selected(), 2u);
    EXPECT_EQ(shown.page->first_row(), 1u);
    shown.click(283, 20);
    EXPECT_EQ(shown.page->first_row(), 0u);
    EXPECT_EQ(shown.page->selected(), 2u);
    EXPECT_TRUE(taken.empty());
    // A click on a line still takes it.
    shown.click(60, 40);
    EXPECT_EQ(taken, std::vector<std::size_t>{2});
}

TEST(mod_page, the_wheel_scrolls_three_rows_a_notch) {
    shown_page text(fixed_page(short_lines(screens::page_content::kind::text, 20)));
    text.notch("mouse:wheel_down");
    EXPECT_EQ(text.page->first_row(), 3u);
    text.notch("mouse:wheel_down");
    text.notch("mouse:wheel_up");
    EXPECT_EQ(text.page->first_row(), 3u);
    for (int i = 0; i < 5; ++i)
        text.notch("mouse:wheel_down");
    EXPECT_EQ(text.page->first_row(), 11u);
    for (int i = 0; i < 5; ++i)
        text.notch("mouse:wheel_up");
    EXPECT_EQ(text.page->first_row(), 0u);
    EXPECT_TRUE(text.up());

    shown_page list(fixed_page(short_lines(screens::page_content::kind::list, 20)));
    list.notch("mouse:wheel_down");
    list.notch("mouse:wheel_down");
    EXPECT_EQ(list.page->first_row(), 6u);
    EXPECT_EQ(list.page->selected(), 6u) << "the line chosen stays on the page";
    list.notch("mouse:wheel_up");
    EXPECT_EQ(list.page->first_row(), 3u);
    EXPECT_EQ(list.page->selected(), 6u);
    list.notch("mouse:wheel_up");
    EXPECT_EQ(list.page->selected(), 6u);
    list.notch("mouse:wheel_up");
    EXPECT_EQ(list.page->first_row(), 0u);
    for (int i = 0; i < 5; ++i)
        list.notch("mouse:wheel_down");
    EXPECT_EQ(list.page->first_row(), 11u);
    EXPECT_EQ(list.page->selected(), 11u);
    list.s.tap("key:down"), list.s.tick();
    EXPECT_EQ(list.page->selected(), 12u);
    EXPECT_EQ(list.page->first_row(), 11u);
}

TEST(mod_page, a_click_in_the_tick_of_a_notch_takes_the_line_last_drawn_there) {
    std::vector<std::size_t> taken;
    auto source = fixed_page(short_lines(screens::page_content::kind::list, 20));
    source.choose = [&](std::size_t line) {
        taken.push_back(line);
        return screens::page_answer{};
    };
    shown_page shown(std::move(source));
    shown.click(60, 40);
    ASSERT_EQ(taken.size(), 1u);
    shown.s.feed({input::input_event::kind::button, "mouse:wheel_down", true, 0, 0});
    shown.s.feed({input::input_event::kind::button, "mouse:wheel_down", false, 0, 0});
    shown.s.tap("mouse:left");
    ASSERT_EQ(taken.size(), 2u);
    EXPECT_EQ(taken[1], taken[0]);
}

TEST(mod_page, keeps_a_line_wrapped_on_several_rows_whole_on_the_page_as_the_wheel_scrolls) {
    // Line 0 takes three rows, the rest one each.
    auto content = short_lines(screens::page_content::kind::list, 20);
    content.lines[0].text = std::string(100, 'w');
    shown_page shown(fixed_page(content));
    ASSERT_EQ(shown.page->laid_out().size(), 22u);
    shown.notch("mouse:wheel_down");
    EXPECT_EQ(shown.page->first_row(), 3u);
    EXPECT_EQ(shown.page->selected(), 1u);
    shown.notch("mouse:wheel_up");
    EXPECT_EQ(shown.page->first_row(), 0u);
    EXPECT_EQ(shown.page->selected(), 1u);
    shown.notch("mouse:wheel_down");
    shown.notch("mouse:wheel_down");
    shown.notch("mouse:wheel_down");
    EXPECT_EQ(shown.page->first_row(), 9u);
    EXPECT_EQ(shown.page->selected(), 7u);
    shown.notch("mouse:wheel_up"), shown.notch("mouse:wheel_up");
    EXPECT_EQ(shown.page->first_row(), 3u);
    EXPECT_EQ(shown.page->selected(), 7u);
    shown.notch("mouse:wheel_up");
    EXPECT_EQ(shown.page->first_row(), 0u);
    EXPECT_EQ(shown.page->selected(), 6u)
        << "the lowest line on the page, as the one chosen left it";
    for (int i = 0; i < 6; ++i)
        shown.s.tap("key:up"), shown.s.tick();
    EXPECT_EQ(shown.page->selected(), 0u);
    shown.notch("mouse:wheel_down");
    EXPECT_EQ(shown.page->first_row(), 3u);
    EXPECT_EQ(shown.page->selected(), 1u) << "line 0 is no longer whole on the page";
}

namespace {
/// A screen that takes pages, and counts the keys it sees.
class taking_screen final : public ui::screen {
public:
    explicit taking_screen(int& seen) : seen_(seen) {}
    std::string_view name() const override { return "taking"; }
    bool takes_pages() const override { return true; }
    ui::screen_action update(ui::screen_context& ctx) override {
        seen_ += ctx.input.code_pressed("key:l") ? 1 : 0;
        return ui::screen_action::none();
    }
    void draw(ui::screen_context&) override {}

private:
    int& seen_;
};
} // namespace

TEST(session_pages, a_key_opens_a_page_only_over_a_screen_that_takes_one) {
    session s(make_font(), ui::default_bindings());
    int asked = 0;
    s.set_page_keys([&](const input::input_state& in) -> std::unique_ptr<ui::screen> {
        ++asked;
        return in.code_pressed("key:l") ? std::make_unique<plain_screen>() : nullptr;
    });
    s.screens().push(std::make_unique<plain_screen>());
    s.tick();
    s.tap("key:l");
    EXPECT_EQ(asked, 0);
    int seen = 0;
    s.screens().push(std::make_unique<taking_screen>(seen));
    s.tick();
    s.tap("key:l");
    ASSERT_EQ(s.screens().size(), 3u);
    EXPECT_EQ(s.screens().top()->name(), "plain");
    EXPECT_EQ(seen, 0) << "the screen under the page does not see the key";
}

namespace {
/// A screen of its own size, that notes where it sees the pointer.
class wide_screen final : public ui::screen {
public:
    explicit wide_screen(std::pair<int, int>& seen) : seen_(seen) {}
    std::string_view name() const override { return "wide"; }
    core::layout_space layout() const override {
        return {640, 360, core::layout_space::pixel_shape::square};
    }
    std::optional<std::pair<int, int>> take_pointer_place() override { return std::pair{400, 300}; }
    ui::screen_action update(ui::screen_context& ctx) override {
        seen_ = {ctx.input.pointer_x(), ctx.input.pointer_y()};
        return ui::screen_action::none();
    }
    void draw(ui::screen_context& ctx) override {
        ctx.renderer.fill_rect({}, {7}, {639, 359, 1, 1});
    }

private:
    std::pair<int, int>& seen_;
};

/// Two pixels to a unit, to see the session's part (the pictures stay a pixel to a unit).
class doubled_presentation final : public present::presentation {
public:
    std::unique_ptr<render::renderer> make_renderer() override {
        return std::make_unique<render::indexed_renderer>();
    }
    int pixels_per_unit(const core::layout_space&) const override { return 2; }
    std::unique_ptr<present::model_painter> make_painter(const space3d::trig&) override {
        return nullptr;
    }
};
} // namespace

TEST(session_layout, gives_the_pointer_and_the_picture_the_space_of_the_screen_on_display) {
    doubled_presentation drawing;
    session s(make_font(), ui::default_bindings(), {}, &drawing);
    std::pair<int, int> seen{};
    s.screens().push(std::make_unique<wide_screen>(seen));
    // The place a screen asks for is told in its units; the window is given pixels of the picture.
    EXPECT_EQ(s.take_pointer_place(), (std::pair{800, 600}));
    s.tick();
    EXPECT_EQ(seen, (std::pair{400, 300}));
    s.feed({input::input_event::kind::pointer, {}, false, 1201, 701});
    s.tick();
    EXPECT_EQ(seen, (std::pair{600, 350}));
    EXPECT_EQ(s.draw().width, 640);
    EXPECT_EQ(s.draw().height, 360);
    // The quit prompt is drawn over the screen, in its space and about its middle.
    s.screens().push(std::make_unique<ui::quit_prompt>());
    const auto& asked = s.draw();
    EXPECT_EQ(asked.width, 640);
    EXPECT_EQ(asked.pixels[359 * 640 + 639], 7) << "the screen under the prompt is still there";
    EXPECT_NE(asked.pixels[180 * 640 + 320], 0);
    // A screen that says nothing has the default space.
    s.screens().push(std::make_unique<plain_screen>());
    EXPECT_EQ(s.draw().width, 320);
    EXPECT_EQ(s.draw().height, 200);
}

TEST(mod_page, finds_the_arrow_heads_under_the_pointer_with_two_pixels_to_a_unit) {
    doubled_presentation drawing;
    shown_page shown(fixed_page(short_lines(screens::page_content::kind::text, 20)), &drawing);
    shown.click(2 * 283 + 1, 2 * 92 + 1);
    EXPECT_EQ(shown.page->first_row(), 1u);
    shown.click(2 * 287 + 1, 2 * 96 + 1);
    EXPECT_EQ(shown.page->first_row(), 2u);
    shown.click(2 * 283, 2 * 20);
    EXPECT_EQ(shown.page->first_row(), 1u);
    shown.click(2 * 276, 2 * 92);
    EXPECT_EQ(shown.page->first_row(), 1u);
}
